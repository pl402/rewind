#include "backend.h"
#include "portalfilepicker.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QLocale>
#include <QUrl>
#include <QtConcurrent>

#include <algorithm>

namespace {

QString cleanLogicalPath(const QString &path) {
    QString p = path.trimmed();
    if (p.isEmpty())
        return "/";
    p.replace('\\', '/');
    if (!p.startsWith('/'))
        p.prepend('/');
    p = QDir::cleanPath(p);
    if (!p.startsWith('/'))
        p.prepend('/');
    return p;
}

QString joinLogicalPath(const QString &base, const QString &name) {
    if (base == "/")
        return "/" + name;
    return base + "/" + name;
}

bool isBinarySample(const QByteArray &data) {
    return data.contains('\0');
}

qint64 copyRecursiveWithProgress(const QString &srcPath,
                                 const QString &dstPath,
                                 const std::atomic_bool &cancelled,
                                 const std::function<void(int, const QString &)> &onProgress,
                                 qint64 &copiedFiles,
                                 qint64 totalFiles,
                                 QString &errorOut) {
    if (cancelled.load()) {
        errorOut = "Cancelled";
        return -1;
    }

    const QFileInfo srcInfo(srcPath);
    if (srcInfo.isDir()) {
        if (!QDir().mkpath(dstPath)) {
            errorOut = QString("Failed to create directory: %1").arg(dstPath);
            return -1;
        }
        const QFileInfoList children = QDir(srcPath).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo &child : children) {
            if (copyRecursiveWithProgress(child.absoluteFilePath(),
                                          dstPath + "/" + child.fileName(),
                                          cancelled,
                                          onProgress,
                                          copiedFiles,
                                          totalFiles,
                                          errorOut)
                < 0) {
                return -1;
            }
        }
        return copiedFiles;
    }

    QDir().mkpath(QFileInfo(dstPath).absolutePath());
    if (QFileInfo::exists(dstPath))
        QFile::remove(dstPath);
    if (!QFile::copy(srcPath, dstPath)) {
        errorOut = QString("Failed to copy: %1").arg(srcPath);
        return -1;
    }
    ++copiedFiles;
    const int pct = totalFiles > 0 ? static_cast<int>((copiedFiles * 100) / totalFiles) : 100;
    if (onProgress)
        onProgress(pct, srcInfo.fileName());
    return copiedFiles;
}

qint64 countFilesRecursive(const QString &path, const std::atomic_bool &cancelled) {
    if (cancelled.load())
        return 0;
    const QFileInfo fi(path);
    if (!fi.isDir())
        return 1;
    qint64 count = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext() && !cancelled.load()) {
        it.next();
        ++count;
    }
    return qMax<qint64>(1, count);
}

} // namespace

Backend::Backend(const QString &configPath,
                 const QString &backupRoot,
                 FilePicker *filePicker,
                 QObject *parent)
    : QObject(parent)
    , m_configPath(configPath.isEmpty() ? RepoConfig::defaultConfigPath() : configPath)
    , m_backupRoot(backupRoot.isEmpty() ? RepoConfig::defaultBackupRoot() : backupRoot)
    , m_filePicker(filePicker ? filePicker : new PortalFilePicker(this))
    , m_restic(new ResticClient(this)) {
    connect(&m_diskWatcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &) {
        rearmDiskWatcher();
        if (!m_demoMode)
            refreshRepos();
    });

    connect(m_restic, &ResticClient::snapshotsLoaded, this, [this](const QList<SnapshotInfo> &snaps) {
        m_snapshots = snaps;
        m_needsPassword = false;
        m_passwordError.clear();
        emit needsPasswordChanged();
        emit passwordErrorChanged();
        emit snapshotsChanged();

        if (!m_snapshots.isEmpty()) {
            m_currentSnapshotIndex = 0;
            emit currentSnapshotChanged();
            setStatus(tr("Mounting repository..."));
            const RepoEntry repo = m_repos.at(m_currentRepoIndex);
            m_restic->mountRepo(repo, currentSessionPassword());
        } else {
            m_currentSnapshotIndex = -1;
            emit currentSnapshotChanged();
            setLoading(false);
            setStatus(tr("Repository has no snapshots."));
            reloadCurrentDirectory();
        }
    });

    connect(m_restic, &ResticClient::snapshotsFailed, this, [this](int, const QString &err, bool authFailed) {
        setLoading(false);
        if (authFailed) {
            m_needsPassword = true;
            m_passwordError = m_sessionPasswords.contains(m_repos.value(m_currentRepoIndex).repoPath)
                                  ? tr("Incorrect repository password.")
                                  : QString();
            if (!m_passwordError.isEmpty())
                m_sessionPasswords.remove(m_repos.value(m_currentRepoIndex).repoPath);
            emit needsPasswordChanged();
            emit passwordErrorChanged();
            setStatus(tr("Password required to unlock repository."));
        } else {
            setError(err);
        }
    });

    connect(m_restic, &ResticClient::mountReady, this, [this](const QString &) {
        setLoading(false);
        emit repoMountedChanged();
        setStatus(tr("Ready"));
        reloadCurrentDirectory();
    });

    connect(m_restic, &ResticClient::mountFailed, this, [this](int, const QString &err, bool authFailed) {
        setLoading(false);
        emit repoMountedChanged();
        if (authFailed) {
            m_needsPassword = true;
            m_passwordError = tr("Incorrect repository password.");
            emit needsPasswordChanged();
            emit passwordErrorChanged();
        } else {
            setError(err);
        }
    });

    connect(m_restic, &ResticClient::unmounted, this, [this]() {
        emit repoMountedChanged();
    });

    connect(m_restic, &ResticClient::searchFinished, this, [this](const QVariantList &results) {
        m_searchLoading = false;
        m_searchResults = results;
        m_searchError.clear();
        emit searchChanged();
    });

    connect(m_restic, &ResticClient::searchFailed, this, [this](const QString &err) {
        m_searchLoading = false;
        m_searchError = err;
        emit searchChanged();
    });

    connect(m_restic, &ResticClient::diffFinished, this, [this](const QVariantList &entries, const QString &summary) {
        m_diffLoading = false;
        m_diffEntries = entries;
        m_diffSummary = summary;
        emit diffChanged();
    });

    connect(m_restic, &ResticClient::diffFailed, this, [this](const QString &err) {
        m_diffLoading = false;
        m_diffSummary = err;
        emit diffChanged();
    });

    connect(m_restic, &ResticClient::textDiffFinished, this, [this](const QString &diffText) {
        m_fileDiffText = diffText;
        emit fileDiffChanged();
    });

    connect(m_restic, &ResticClient::remoteRestoreOutput, this, [this](const QString &line) {
        if (m_remoteDryRunLoading) {
            if (!m_remoteDryRunOutput.isEmpty())
                m_remoteDryRunOutput += '\n';
            m_remoteDryRunOutput += line;
            emit remoteRestoreChanged();
        } else {
            if (!m_restoreLog.isEmpty())
                m_restoreLog += '\n';
            m_restoreLog += line;
            emit restoreChanged();
        }
    });

    connect(m_restic, &ResticClient::remoteRestoreFinished, this, [this](bool dryRun, bool success, const QString &err) {
        if (dryRun) {
            m_remoteDryRunLoading = false;
            if (!success && !err.isEmpty()) {
                if (!m_remoteDryRunOutput.isEmpty())
                    m_remoteDryRunOutput += '\n';
                m_remoteDryRunOutput += err;
            }
            if (m_remoteDryRunOutput.isEmpty())
                m_remoteDryRunOutput = tr("No changes required (target is already up to date).");
            emit remoteRestoreChanged();
        } else {
            m_restoreBusy = false;
            m_restoreLocker.reset();
            m_restoreProgress = success ? 100 : 0;
            m_restoreStatus = success ? tr("Remote restore completed.") : err;
            emit restoreChanged();
        }
    });

    connect(&m_historyWatcher, &QFutureWatcher<QVariantList>::finished, this, [this]() {
        m_historyLoading = false;
        m_fileHistory = m_historyWatcher.result();
        emit historyChanged();
    });

    connect(m_restic, &ResticClient::forgetDryRunFinished, this,
            [this](const QVariantList &items, int keepCount, int removeCount, const QString &err) {
                m_cleanupDryRunLoading = false;
                if (!err.isEmpty()) {
                    m_cleanupDryRunReady = false;
                    m_cleanupError = err;
                    m_cleanupItems.clear();
                    m_cleanupKeepCount = 0;
                    m_cleanupRemoveCount = 0;
                } else {
                    m_cleanupDryRunReady = true;
                    m_cleanupError.clear();
                    m_cleanupItems = items;
                    m_cleanupKeepCount = keepCount;
                    m_cleanupRemoveCount = removeCount;
                }
                emit cleanupChanged();
            });

    connect(m_restic, &ResticClient::cleanupOutput, this, [this](const QString &line) {
        if (!m_cleanupLog.isEmpty())
            m_cleanupLog += '\n';
        m_cleanupLog += line;
        emit cleanupChanged();
    });

    connect(m_restic, &ResticClient::cleanupProgress, this,
            [this](int percent, const QString &detail, const QString &stageKey) {
                if (!stageKey.isEmpty()) {
                    if (stageKey == "analyzing")
                        m_cleanupStageLabel = tr("Analyzing snapshots...");
                    else if (stageKey == "scanning")
                        m_cleanupStageLabel = tr("Scanning packs...");
                    else if (stageKey == "repacking")
                        m_cleanupStageLabel = tr("Repacking data...");
                    else if (stageKey == "rebuilding")
                        m_cleanupStageLabel = tr("Rebuilding index...");
                    else if (stageKey == "removing_packs")
                        m_cleanupStageLabel = tr("Removing old packs...");
                    else if (stageKey == "prune")
                        m_cleanupStageLabel = tr("Starting prune...");
                    if (percent < 0)
                        m_cleanupProgress = -1;
                }
                if (percent >= 0)
                    m_cleanupProgress = percent;
                m_cleanupStageText = detail.isEmpty()
                                         ? m_cleanupStageLabel
                                         : (m_cleanupStageLabel + QStringLiteral(" — ") + detail);
                if (m_cleanupBusy)
                    setStatus(m_cleanupStageText);
                emit cleanupChanged();
            });

    connect(m_restic, &ResticClient::cleanupFinished, this, [this](bool success, int exitCode, const QString &err) {
        m_cleanupBusy = false;
        m_pendingForgetAfterUnlock = false;
        m_cleanupLocker.reset();
        if (success) {
            m_cleanupError.clear();
            m_cleanupRepoLocked = false;
            m_cleanupDryRunReady = false;
            m_cleanupProgress = 100;
            m_cleanupStageText = tr("Cleanup completed.");
            setStatus(tr("Cleanup completed."));
            if (!m_cleanupLog.isEmpty())
                m_cleanupLog += '\n';
            m_cleanupLog += tr("Cleanup completed.");
            emit cleanupChanged();
            if (!m_demoMode)
                openCurrentRepo();
        } else {
            m_cleanupError = err;
            m_cleanupRepoLocked = (exitCode == 11);
            setStatus(err);
            emit cleanupChanged();
        }
    });

    connect(m_restic, &ResticClient::unlockFinished, this, [this](bool success, const QString &err) {
        if (success && m_pendingForgetAfterUnlock && m_currentRepoIndex >= 0 && m_currentRepoIndex < m_repos.size()) {
            m_pendingForgetAfterUnlock = false;
            m_cleanupError.clear();
            m_cleanupRepoLocked = false;
            m_cleanupProgress = -1;
            m_cleanupStageLabel = m_cleanupPrune
                                      ? tr("Deleting snapshots & pruning...")
                                      : tr("Deleting snapshots...");
            m_cleanupStageText = m_cleanupStageLabel;
            if (!m_cleanupLog.isEmpty())
                m_cleanupLog += '\n';
            m_cleanupLog += m_cleanupPrune
                                ? tr("Running restic forget --prune...")
                                : tr("Running restic forget...");
            emit cleanupChanged();
            m_restic->runForgetExecute(m_repos.at(m_currentRepoIndex),
                                       currentSessionPassword(),
                                       m_keepDaily,
                                       m_keepWeekly,
                                       m_keepMonthly,
                                       m_keepYearly,
                                       m_cleanupPrune,
                                       m_cleanupLowImpact);
            return;
        }

        m_pendingForgetAfterUnlock = false;
        m_cleanupBusy = false;
        m_cleanupLocker.reset();
        if (success) {
            m_cleanupError.clear();
            m_cleanupRepoLocked = false;
            if (!m_cleanupLog.isEmpty())
                m_cleanupLog += '\n';
            m_cleanupLog += tr("Stale locks removed. You can now apply cleanup.");
            setStatus(tr("Stale locks removed. You can now apply cleanup."));
        } else {
            m_cleanupError = err;
            setStatus(err);
        }
        emit cleanupChanged();
    });

    rearmDiskWatcher();
    refreshRepos();
}

Backend::~Backend() {
    if (m_restoreCancel)
        m_restoreCancel->store(true);
    m_restic->unmountRepo();
}

void Backend::setDemoState(const QString &mountedRoot,
                           const QList<RepoEntry> &repos,
                           const QList<SnapshotInfo> &snapshots,
                           bool demoMode) {
    m_demoMode = demoMode;
    m_restic->setMountedRootOverride(mountedRoot);
    m_repos = repos;
    m_backupDiskMounted = true;
    m_currentRepoIndex = m_repos.isEmpty() ? -1 : 0;
    m_snapshots = snapshots;
    m_currentSnapshotIndex = m_snapshots.isEmpty() ? -1 : 0;
    m_needsPassword = false;
    m_passwordError.clear();
    m_loading = false;
    m_errorMessage.clear();
    m_statusMessage = tr("Ready");

    emit backupDiskMountedChanged();
    emit reposChanged();
    emit currentRepoChanged();
    emit repoMountedChanged();
    emit snapshotsChanged();
    emit currentSnapshotChanged();
    emit needsPasswordChanged();
    emit passwordErrorChanged();
    emit loadingChanged();
    emit errorMessageChanged();
    emit statusMessageChanged();

    reloadCurrentDirectory();
}

QVariantList Backend::repos() const {
    QVariantList out;
    for (const RepoEntry &r : m_repos)
        out.append(r.toVariantMap());
    return out;
}

QString Backend::currentRepoName() const {
    if (m_currentRepoIndex >= 0 && m_currentRepoIndex < m_repos.size())
        return m_repos.at(m_currentRepoIndex).name;
    return {};
}

QVariantList Backend::snapshots() const {
    QVariantList out;
    for (const SnapshotInfo &s : m_snapshots)
        out.append(s.toVariantMap());
    return out;
}

QString Backend::currentSnapshotShortId() const {
    if (m_currentSnapshotIndex >= 0 && m_currentSnapshotIndex < m_snapshots.size())
        return m_snapshots.at(m_currentSnapshotIndex).shortId;
    return {};
}

QString Backend::currentSnapshotDate() const {
    if (m_currentSnapshotIndex >= 0 && m_currentSnapshotIndex < m_snapshots.size())
        return m_snapshots.at(m_currentSnapshotIndex).displayDate;
    return {};
}

bool Backend::hasOlderSnapshot() const {
    return m_currentSnapshotIndex >= 0 && (m_currentSnapshotIndex + 1) < m_snapshots.size();
}

bool Backend::hasNewerSnapshot() const {
    return m_currentSnapshotIndex > 0;
}

QVariantList Backend::breadcrumbs() const {
    QVariantList crumbs;
    crumbs.append(QVariantMap{{"label", "/"}, {"path", "/"}});
    if (m_currentPath == "/")
        return crumbs;
    const QStringList parts = m_currentPath.split('/', Qt::SkipEmptyParts);
    QString acc;
    for (const QString &part : parts) {
        acc += "/" + part;
        crumbs.append(QVariantMap{{"label", part}, {"path", acc}});
    }
    return crumbs;
}

QVariantMap Backend::selectedEntry() const {
    if (m_selectedEntryIndex >= 0 && m_selectedEntryIndex < m_filteredEntries.size())
        return m_filteredEntries.at(m_selectedEntryIndex).toMap();
    return {};
}

void Backend::setFilterText(const QString &text) {
    if (m_filterText == text)
        return;
    m_filterText = text;
    emit filterTextChanged();
    applyFilterAndSort();
}

void Backend::setSortBy(const QString &sortBy) {
    if (m_sortBy == sortBy)
        return;
    m_sortBy = sortBy;
    emit sortChanged();
    applyFilterAndSort();
}

void Backend::setSortDescending(bool desc) {
    if (m_sortDescending == desc)
        return;
    m_sortDescending = desc;
    emit sortChanged();
    applyFilterAndSort();
}

void Backend::toggleSort(const QString &field) {
    if (field.isEmpty())
        return;
    if (m_sortBy == field) {
        m_sortDescending = !m_sortDescending;
    } else {
        m_sortBy = field;
        m_sortDescending = false;
    }
    emit sortChanged();
    applyFilterAndSort();
}

void Backend::setSelectedEntryIndex(int index) {
    if (index < -1 || index >= m_filteredEntries.size())
        index = m_filteredEntries.isEmpty() ? -1 : 0;
    if (m_selectedEntryIndex == index)
        return;
    m_selectedEntryIndex = index;
    emit selectedEntryChanged();
    if (m_previewOpen)
        refreshPreviewForSelection();
}

void Backend::setRemoteSshTarget(const QString &target) {
    if (m_remoteSshTarget == target)
        return;
    m_remoteSshTarget = target;
    emit remoteRestoreChanged();
}

void Backend::setRemoteDestPath(const QString &path) {
    if (m_remoteDestPath == path)
        return;
    m_remoteDestPath = path;
    emit remoteRestoreChanged();
}

void Backend::setRemoteUseSudo(bool useSudo) {
    if (m_remoteUseSudo == useSudo)
        return;
    m_remoteUseSudo = useSudo;
    emit remoteRestoreChanged();
}

void Backend::setKeepDaily(int value) {
    const int clamped = qMax(0, value);
    if (m_keepDaily == clamped)
        return;
    m_keepDaily = clamped;
    m_cleanupDryRunReady = false;
    emit cleanupChanged();
}

void Backend::setKeepWeekly(int value) {
    const int clamped = qMax(0, value);
    if (m_keepWeekly == clamped)
        return;
    m_keepWeekly = clamped;
    m_cleanupDryRunReady = false;
    emit cleanupChanged();
}

void Backend::setKeepMonthly(int value) {
    const int clamped = qMax(0, value);
    if (m_keepMonthly == clamped)
        return;
    m_keepMonthly = clamped;
    m_cleanupDryRunReady = false;
    emit cleanupChanged();
}

void Backend::setKeepYearly(int value) {
    const int clamped = qMax(0, value);
    if (m_keepYearly == clamped)
        return;
    m_keepYearly = clamped;
    m_cleanupDryRunReady = false;
    emit cleanupChanged();
}

void Backend::setCleanupPrune(bool prune) {
    if (m_cleanupPrune == prune)
        return;
    m_cleanupPrune = prune;
    emit cleanupChanged();
}

void Backend::setCleanupLowImpact(bool lowImpact) {
    if (m_cleanupLowImpact == lowImpact)
        return;
    m_cleanupLowImpact = lowImpact;
    emit cleanupChanged();
}

void Backend::rearmDiskWatcher() {
    if (!m_diskWatcher.directories().isEmpty())
        m_diskWatcher.removePaths(m_diskWatcher.directories());

    const bool mountedNow = !m_backupRoot.isEmpty() && QDir(m_backupRoot).exists();
    if (m_backupDiskMounted != mountedNow) {
        m_backupDiskMounted = mountedNow;
        emit backupDiskMountedChanged();
    }

    QString watchPath = m_backupRoot;
    while (!watchPath.isEmpty() && !QDir(watchPath).exists()) {
        const QString parent = QFileInfo(watchPath).absolutePath();
        if (parent == watchPath)
            break;
        watchPath = parent;
    }
    if (!watchPath.isEmpty() && QDir(watchPath).exists())
        m_diskWatcher.addPath(watchPath);
}

void Backend::refreshRepos() {
    if (m_demoMode)
        return;

    const QString prevRepoPath = (m_currentRepoIndex >= 0 && m_currentRepoIndex < m_repos.size())
                                     ? m_repos.at(m_currentRepoIndex).repoPath
                                     : QString();

    m_repos = RepoConfig::loadRepos(m_configPath, m_backupRoot);
    emit reposChanged();

    int nextIndex = -1;
    if (!prevRepoPath.isEmpty()) {
        for (int i = 0; i < m_repos.size(); ++i) {
            if (m_repos.at(i).repoPath == prevRepoPath) {
                nextIndex = i;
                break;
            }
        }
    }
    if (nextIndex < 0 && !m_repos.isEmpty()) {
        for (int i = 0; i < m_repos.size(); ++i) {
            if (m_repos.at(i).available) {
                nextIndex = i;
                break;
            }
        }
        if (nextIndex < 0)
            nextIndex = 0;
    }

    if (nextIndex != m_currentRepoIndex) {
        m_currentRepoIndex = nextIndex;
        emit currentRepoChanged();
        openCurrentRepo();
    } else if (m_currentRepoIndex >= 0 && !m_restic->isMounted() && m_repos.at(m_currentRepoIndex).available) {
        openCurrentRepo();
    }
}

void Backend::selectRepo(int index) {
    if (index < 0 || index >= m_repos.size() || index == m_currentRepoIndex)
        return;
    m_currentRepoIndex = index;
    m_currentPath = "/";
    emit currentRepoChanged();
    emit currentPathChanged();
    if (m_demoMode) {
        reloadCurrentDirectory();
        return;
    }
    openCurrentRepo();
}

QString Backend::currentSessionPassword() const {
    if (m_currentRepoIndex < 0 || m_currentRepoIndex >= m_repos.size())
        return {};
    return m_sessionPasswords.value(m_repos.at(m_currentRepoIndex).repoPath);
}

void Backend::openCurrentRepo() {
    m_restic->unmountRepo();
    emit repoMountedChanged();

    m_snapshots.clear();
    m_currentSnapshotIndex = -1;
    m_allEntries.clear();
    m_filteredEntries.clear();
    m_selectedEntryIndex = -1;
    m_errorMessage.clear();
    m_needsPassword = false;
    m_passwordError.clear();

    emit snapshotsChanged();
    emit currentSnapshotChanged();
    emit entriesChanged();
    emit selectedEntryChanged();
    emit errorMessageChanged();
    emit needsPasswordChanged();
    emit passwordErrorChanged();

    if (m_currentRepoIndex < 0 || m_currentRepoIndex >= m_repos.size()) {
        setStatus(tr("No repository selected."));
        return;
    }

    const RepoEntry &repo = m_repos.at(m_currentRepoIndex);
    if (!repo.available) {
        setStatus(tr("Repository is currently unavailable: %1").arg(repo.repoPath));
        return;
    }

    if (repo.passwordFile.isEmpty() && repo.passwordCommand.isEmpty() && currentSessionPassword().isEmpty()) {
        m_needsPassword = true;
        m_passwordError.clear();
        setLoading(false);
        setStatus(tr("Password required to unlock repository."));
        emit needsPasswordChanged();
        emit passwordErrorChanged();
        return;
    }

    setLoading(true);
    setStatus(tr("Loading snapshots..."));
    m_restic->fetchSnapshots(repo, currentSessionPassword());
}

void Backend::unlockWithPassword(const QString &password) {
    if (m_currentRepoIndex < 0 || m_currentRepoIndex >= m_repos.size())
        return;
    const QString path = m_repos.at(m_currentRepoIndex).repoPath;
    m_sessionPasswords.insert(path, password);
    m_needsPassword = false;
    m_passwordError.clear();
    emit needsPasswordChanged();
    emit passwordErrorChanged();
    openCurrentRepo();
}

void Backend::addOrUpdateRepo(const QVariantMap &repoMap, int editIndex) {
    RepoEntry entry = RepoEntry::fromVariantMap(repoMap);
    if (entry.repoPath.isEmpty())
        return;
    entry.autoDiscovered = false;
    entry.available = RepoConfig::isRemoteRepoPath(entry.repoPath) || QDir(entry.repoPath).exists();

    QList<RepoEntry> persisted;
    for (int i = 0; i < m_repos.size(); ++i) {
        if (i == editIndex) {
            persisted.append(entry);
        } else if (!m_repos.at(i).autoDiscovered) {
            persisted.append(m_repos.at(i));
        }
    }
    if (editIndex < 0 || editIndex >= m_repos.size())
        persisted.append(entry);

    RepoConfig::saveRepos(m_configPath, persisted);
    refreshRepos();
}

void Backend::removeRepo(int index) {
    if (index < 0 || index >= m_repos.size())
        return;
    QList<RepoEntry> persisted;
    for (int i = 0; i < m_repos.size(); ++i) {
        if (i != index && !m_repos.at(i).autoDiscovered)
            persisted.append(m_repos.at(i));
    }
    RepoConfig::saveRepos(m_configPath, persisted);
    refreshRepos();
}

void Backend::selectSnapshot(int index) {
    if (index < 0 || index >= m_snapshots.size() || index == m_currentSnapshotIndex)
        return;
    const QString selectedName = selectedEntry().value("name").toString();
    m_currentSnapshotIndex = index;
    emit currentSnapshotChanged();
    reloadCurrentDirectory(selectedName);
}

void Backend::stepOlderSnapshot() {
    if (hasOlderSnapshot())
        selectSnapshot(m_currentSnapshotIndex + 1);
}

void Backend::stepNewerSnapshot() {
    if (hasNewerSnapshot())
        selectSnapshot(m_currentSnapshotIndex - 1);
}

void Backend::navigateTo(const QString &path) {
    const QString target = cleanLogicalPath(path);
    if (target == m_currentPath && !m_pathMissingInSnapshot)
        return;
    m_currentPath = target;
    emit currentPathChanged();
    reloadCurrentDirectory();
}

void Backend::activateSelected() {
    const QVariantMap sel = selectedEntry();
    if (sel.isEmpty())
        return;
    if (sel.value("isDir").toBool()) {
        navigateTo(sel.value("path").toString());
    } else {
        togglePreview();
    }
}

void Backend::navigateUp() {
    if (m_currentPath == "/")
        return;
    const int slash = m_currentPath.lastIndexOf('/');
    const QString parent = (slash <= 0) ? "/" : m_currentPath.left(slash);
    navigateTo(parent);
}

void Backend::jumpToNearestParent() {
    if (!m_nearestExistingParent.isEmpty())
        navigateTo(m_nearestExistingParent);
}

QString Backend::snapshotRootPath(const QString &shortId) const {
    const QString root = m_restic->mountedRoot();
    if (root.isEmpty() || shortId.isEmpty())
        return {};
    return root + "/ids/" + shortId;
}

QString Backend::resolvePhysicalPath(const QString &shortId, const QString &logicalPath) const {
    const QString snapRoot = snapshotRootPath(shortId);
    if (snapRoot.isEmpty())
        return {};
    const QString clean = cleanLogicalPath(logicalPath);
    if (clean == "/")
        return snapRoot;
    return snapRoot + clean;
}

void Backend::reloadCurrentDirectory(const QString &preferredSelectionName) {
    m_allEntries.clear();
    m_pathMissingInSnapshot = false;
    m_nearestExistingParent = "/";

    const QString shortId = currentSnapshotShortId();
    const QString snapRoot = snapshotRootPath(shortId);
    if (snapRoot.isEmpty() || !QDir(snapRoot).exists()) {
        m_filteredEntries.clear();
        m_selectedEntryIndex = -1;
        emit entriesChanged();
        emit selectedEntryChanged();
        if (m_previewOpen)
            refreshPreviewForSelection();
        return;
    }

    const QString physDir = resolvePhysicalPath(shortId, m_currentPath);
    const QFileInfo dirInfo(physDir);
    if (!dirInfo.exists() || !dirInfo.isDir()) {
        m_pathMissingInSnapshot = true;
        QString probe = m_currentPath;
        while (probe != "/") {
            const int slash = probe.lastIndexOf('/');
            probe = (slash <= 0) ? "/" : probe.left(slash);
            const QString probePhys = resolvePhysicalPath(shortId, probe);
            if (QDir(probePhys).exists()) {
                m_nearestExistingParent = probe;
                break;
            }
        }
        m_filteredEntries.clear();
        m_selectedEntryIndex = -1;
        emit entriesChanged();
        emit selectedEntryChanged();
        if (m_previewOpen)
            refreshPreviewForSelection();
        return;
    }

    const QFileInfoList list = QDir(physDir).entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    const QLocale loc;
    for (const QFileInfo &fi : list) {
        const bool isDir = fi.isDir();
        const qint64 size = isDir ? 0 : fi.size();
        const qint64 mtimeMs = fi.lastModified().toMSecsSinceEpoch();
        const QString displaySize = isDir ? QStringLiteral("—") : loc.formattedDataSize(size);
        const QString displayDate = fi.lastModified().toString("yyyy-MM-dd HH:mm");

        m_allEntries.append(QVariantMap{
            {"name", fi.fileName()},
            {"path", joinLogicalPath(m_currentPath, fi.fileName())},
            {"isDir", isDir},
            {"size", size},
            {"displaySize", displaySize},
            {"mtimeMs", mtimeMs},
            {"displayDate", displayDate},
            {"physicalPath", fi.absoluteFilePath()},
        });
    }

    applyFilterAndSort(preferredSelectionName);
}

void Backend::applyFilterAndSort(const QString &preferredSelectionName) {
    QString selName = preferredSelectionName;
    if (selName.isEmpty())
        selName = selectedEntry().value("name").toString();

    m_filteredEntries.clear();
    const QString needle = m_filterText.trimmed();
    for (const QVariant &v : m_allEntries) {
        const QVariantMap m = v.toMap();
        if (!needle.isEmpty() && !m.value("name").toString().contains(needle, Qt::CaseInsensitive))
            continue;
        m_filteredEntries.append(m);
    }

    std::sort(m_filteredEntries.begin(), m_filteredEntries.end(), [this](const QVariant &va, const QVariant &vb) {
        const QVariantMap a = va.toMap();
        const QVariantMap b = vb.toMap();
        const bool aDir = a.value("isDir").toBool();
        const bool bDir = b.value("isDir").toBool();
        if (aDir != bDir)
            return aDir; // Directories always first

        int cmp = 0;
        if (m_sortBy == "size") {
            const qint64 sa = a.value("size").toLongLong();
            const qint64 sb = b.value("size").toLongLong();
            cmp = (sa < sb) ? -1 : (sa > sb ? 1 : 0);
        } else if (m_sortBy == "mtime") {
            const qint64 ma = a.value("mtimeMs").toLongLong();
            const qint64 mb = b.value("mtimeMs").toLongLong();
            cmp = (ma < mb) ? -1 : (ma > mb ? 1 : 0);
        }
        if (cmp == 0) {
            cmp = QString::compare(a.value("name").toString(),
                                   b.value("name").toString(),
                                   Qt::CaseInsensitive);
        }
        return m_sortDescending ? (cmp > 0) : (cmp < 0);
    });

    int nextIdx = m_filteredEntries.isEmpty() ? -1 : 0;
    if (!selName.isEmpty()) {
        for (int i = 0; i < m_filteredEntries.size(); ++i) {
            if (m_filteredEntries.at(i).toMap().value("name").toString() == selName) {
                nextIdx = i;
                break;
            }
        }
    }

    m_selectedEntryIndex = nextIdx;
    emit entriesChanged();
    emit selectedEntryChanged();
    if (m_previewOpen)
        refreshPreviewForSelection();
}

void Backend::togglePreview() {
    m_previewOpen = !m_previewOpen;
    if (m_previewOpen) {
        refreshPreviewForSelection();
    } else {
        emit previewChanged();
    }
}

void Backend::closePreview() {
    if (!m_previewOpen)
        return;
    m_previewOpen = false;
    emit previewChanged();
}

void Backend::refreshPreviewForSelection() {
    m_previewText.clear();
    m_previewImageUrl.clear();
    m_previewTruncated = false;
    m_previewMeta.clear();

    const QVariantMap sel = selectedEntry();
    if (sel.isEmpty()) {
        m_previewKind = "none";
        emit previewChanged();
        return;
    }

    m_previewMeta = sel;
    const QString phys = sel.value("physicalPath").toString();
    const QFileInfo fi(phys);
    if (!fi.exists()) {
        m_previewKind = "missing";
        emit previewChanged();
        return;
    }

    if (sel.value("isDir").toBool()) {
        m_previewKind = "directory";
        const int itemCount = QDir(phys).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).size();
        m_previewMeta.insert("itemCount", itemCount);
        emit previewChanged();
        return;
    }

    const QByteArray imgFormat = QImageReader::imageFormat(phys);
    if (!imgFormat.isEmpty()) {
        m_previewKind = "image";
        m_previewImageUrl = QUrl::fromLocalFile(phys).toString();
        emit previewChanged();
        return;
    }

    QFile file(phys);
    if (!file.open(QIODevice::ReadOnly)) {
        m_previewKind = "binary";
        emit previewChanged();
        return;
    }

    constexpr qint64 kMaxPreviewBytes = 64 * 1024;
    const QByteArray data = file.read(kMaxPreviewBytes + 1);
    if (isBinarySample(data.left(4096))) {
        m_previewKind = "binary";
        emit previewChanged();
        return;
    }

    m_previewKind = "text";
    m_previewTruncated = data.size() > kMaxPreviewBytes;
    m_previewText = QString::fromUtf8(m_previewTruncated ? data.left(kMaxPreviewBytes) : data);
    emit previewChanged();
}

void Backend::openExternally() {
    const QVariantMap sel = selectedEntry();
    const QString phys = sel.value("physicalPath").toString();
    if (!phys.isEmpty() && QFileInfo::exists(phys))
        QDesktopServices::openUrl(QUrl::fromLocalFile(phys));
}

void Backend::toggleHistory() {
    if (m_historyOpen) {
        m_historyOpen = false;
        emit historyChanged();
        return;
    }
    const QVariantMap sel = selectedEntry();
    if (sel.isEmpty())
        return;
    loadFileHistory(sel.value("path").toString());
}

void Backend::loadFileHistory(const QString &logicalPath) {
    const QString clean = cleanLogicalPath(logicalPath);
    const QString mountRoot = m_restic->mountedRoot();
    if (mountRoot.isEmpty() || m_snapshots.isEmpty())
        return;

    m_historyOpen = true;
    m_historyLoading = true;
    m_historyTargetPath = clean;
    m_fileHistory.clear();
    emit historyChanged();

    const QList<SnapshotInfo> snaps = m_snapshots;
    auto future = QtConcurrent::run([mountRoot, snaps, clean]() -> QVariantList {
        QVariantList out;
        qint64 prevSize = -1;
        qint64 prevMtime = -1;
        bool prevExists = false;
        const QLocale loc;

        // Walk oldest -> newest to detect changes, then reverse for newest-first display
        for (int i = snaps.size() - 1; i >= 0; --i) {
            const SnapshotInfo &s = snaps.at(i);
            const QString phys = mountRoot + "/ids/" + s.shortId + (clean == "/" ? "" : clean);
            const QFileInfo fi(phys);
            const bool exists = fi.exists();
            const qint64 size = exists && !fi.isDir() ? fi.size() : 0;
            const qint64 mtime = exists ? fi.lastModified().toMSecsSinceEpoch() : 0;

            bool changed = false;
            if (exists && !prevExists)
                changed = true;
            else if (exists && prevExists && (size != prevSize || mtime != prevMtime))
                changed = true;

            if (exists) {
                out.append(QVariantMap{
                    {"snapshotShortId", s.shortId},
                    {"displayDate", s.displayDate},
                    {"hostname", s.hostname},
                    {"size", size},
                    {"displaySize", fi.isDir() ? QStringLiteral("—") : loc.formattedDataSize(size)},
                    {"changed", changed},
                });
            }
            prevExists = exists;
            prevSize = size;
            prevMtime = mtime;
        }
        std::reverse(out.begin(), out.end());
        return out;
    });
    m_historyWatcher.setFuture(future);
}

void Backend::jumpToSnapshotAndPath(const QString &shortId, const QString &logicalPath) {
    int snapIdx = -1;
    for (int i = 0; i < m_snapshots.size(); ++i) {
        if (m_snapshots.at(i).shortId == shortId || m_snapshots.at(i).id == shortId) {
            snapIdx = i;
            break;
        }
    }
    if (snapIdx < 0)
        return;

    const QString clean = cleanLogicalPath(logicalPath);
    const QFileInfo fi(clean);
    const QString dirPath = (clean == "/") ? "/" : fi.path();
    const QString targetName = (clean == "/") ? QString() : fi.fileName();

    m_currentSnapshotIndex = snapIdx;
    m_currentPath = dirPath.isEmpty() ? "/" : dirPath;
    emit currentSnapshotChanged();
    emit currentPathChanged();
    reloadCurrentDirectory(targetName);
}

void Backend::runGlobalSearch(const QString &query, bool allSnapshots) {
    if (m_currentRepoIndex < 0 || m_currentRepoIndex >= m_repos.size())
        return;
    if (query.trimmed().isEmpty())
        return;

    m_searchLoading = true;
    m_searchResults.clear();
    m_searchError.clear();
    emit searchChanged();

    const QString snapId = allSnapshots ? QString() : currentSnapshotShortId();
    m_restic->searchFiles(m_repos.at(m_currentRepoIndex), currentSessionPassword(), query, snapId);
}

void Backend::cancelGlobalSearch() {
    m_restic->cancelSearch();
    if (m_searchLoading) {
        m_searchLoading = false;
        emit searchChanged();
    }
}

void Backend::openSearchResult(const QString &snapshotShortId, const QString &logicalPath, bool isDir) {
    if (isDir) {
        int snapIdx = -1;
        for (int i = 0; i < m_snapshots.size(); ++i) {
            if (m_snapshots.at(i).shortId == snapshotShortId) {
                snapIdx = i;
                break;
            }
        }
        if (snapIdx >= 0) {
            m_currentSnapshotIndex = snapIdx;
            m_currentPath = cleanLogicalPath(logicalPath);
            emit currentSnapshotChanged();
            emit currentPathChanged();
            reloadCurrentDirectory();
        }
    } else {
        jumpToSnapshotAndPath(snapshotShortId, logicalPath);
    }
}

void Backend::compareWithSnapshot(int otherSnapshotIndex) {
    if (m_currentRepoIndex < 0 || m_currentRepoIndex >= m_repos.size())
        return;
    if (m_currentSnapshotIndex < 0 || otherSnapshotIndex < 0 || otherSnapshotIndex >= m_snapshots.size())
        return;

    m_compareSnapshotIndex = otherSnapshotIndex;
    m_diffLoading = true;
    m_diffEntries.clear();
    m_diffSummary.clear();
    m_fileDiffPath.clear();
    m_fileDiffText.clear();
    emit diffChanged();
    emit fileDiffChanged();

    const QString snapA = m_snapshots.at(otherSnapshotIndex).shortId;
    const QString snapB = m_snapshots.at(m_currentSnapshotIndex).shortId;

    if (m_demoMode) {
        const QString rootA = snapshotRootPath(snapA);
        const QString rootB = snapshotRootPath(snapB);
        QSet<QString> filesA, filesB;
        QDirIterator itA(rootA, QDir::Files, QDirIterator::Subdirectories);
        while (itA.hasNext()) {
            itA.next();
            filesA.insert("/" + QDir(rootA).relativeFilePath(itA.filePath()));
        }
        QDirIterator itB(rootB, QDir::Files, QDirIterator::Subdirectories);
        while (itB.hasNext()) {
            itB.next();
            filesB.insert("/" + QDir(rootB).relativeFilePath(itB.filePath()));
        }
        QSet<QString> all = filesA;
        all.unite(filesB);
        QStringList sorted = all.values();
        sorted.sort();
        int added = 0, modified = 0, removed = 0;
        for (const QString &p : sorted) {
            const bool inA = filesA.contains(p);
            const bool inB = filesB.contains(p);
            if (!inA && inB) {
                ++added;
                m_diffEntries.append(QVariantMap{{"path", p}, {"modifier", "+"}});
            } else if (inA && !inB) {
                ++removed;
                m_diffEntries.append(QVariantMap{{"path", p}, {"modifier", "-"}});
            } else {
                QFile fa(rootA + p), fb(rootB + p);
                if (fa.open(QIODevice::ReadOnly) && fb.open(QIODevice::ReadOnly) && fa.readAll() != fb.readAll()) {
                    ++modified;
                    m_diffEntries.append(QVariantMap{{"path", p}, {"modifier", "M"}});
                }
            }
        }
        m_diffLoading = false;
        m_diffSummary = tr("Added: %1, Modified: %2, Removed: %3").arg(added).arg(modified).arg(removed);
        emit diffChanged();
        if (!m_diffEntries.isEmpty())
            inspectDiffEntry(m_diffEntries.first().toMap().value("path").toString());
        return;
    }

    m_restic->diffSnapshots(m_repos.at(m_currentRepoIndex), currentSessionPassword(), snapA, snapB);
}

void Backend::inspectDiffEntry(const QString &logicalPath) {
    if (m_currentSnapshotIndex < 0 || m_compareSnapshotIndex < 0 || m_compareSnapshotIndex >= m_snapshots.size())
        return;
    m_fileDiffPath = logicalPath;
    m_fileDiffText = tr("Loading diff...");
    emit fileDiffChanged();

    const QString pathA = resolvePhysicalPath(m_snapshots.at(m_compareSnapshotIndex).shortId, logicalPath);
    const QString pathB = resolvePhysicalPath(m_snapshots.at(m_currentSnapshotIndex).shortId, logicalPath);
    if (!QFileInfo::exists(pathA) && !QFileInfo::exists(pathB)) {
        m_fileDiffText = tr("File is not available in mounted snapshots.");
        emit fileDiffChanged();
        return;
    }
    const QString effectiveA = QFileInfo::exists(pathA) ? pathA : QStringLiteral("/dev/null");
    const QString effectiveB = QFileInfo::exists(pathB) ? pathB : QStringLiteral("/dev/null");
    m_restic->runTextDiff(effectiveA, effectiveB);
}

void Backend::restoreSelectedLocally() {
    const QVariantMap sel = selectedEntry();
    if (sel.isEmpty() || m_restoreBusy)
        return;
    const QString logicalPath = sel.value("path").toString();
    m_filePicker->pickDirectory(tr("Choose restore destination"), QDir::homePath(), [this, logicalPath](const QString &destDir) {
        if (!destDir.isEmpty())
            restorePathLocallyTo(logicalPath, destDir);
    });
}

void Backend::restorePathLocallyTo(const QString &logicalPath, const QString &destDir) {
    if (m_restoreBusy || destDir.isEmpty())
        return;
    const QString shortId = currentSnapshotShortId();
    const QString srcPhys = resolvePhysicalPath(shortId, logicalPath);
    const QFileInfo srcInfo(srcPhys);
    if (!srcInfo.exists()) {
        m_restoreStatus = tr("Source path does not exist in this snapshot.");
        emit restoreChanged();
        return;
    }

    QString targetPath = QDir(destDir).filePath(srcInfo.fileName());
    if (QFileInfo::exists(targetPath)) {
        targetPath += ".restored-" + shortId;
    }

    m_restoreBusy = true;
    m_restoreProgress = 0;
    m_restoreStatus = tr("Restoring %1...").arg(srcInfo.fileName());
    m_restoreLog = targetPath;
    m_restoreCancel = std::make_shared<std::atomic_bool>(false);
    m_restoreLocker = std::make_unique<QEventLoopLocker>();
    emit restoreChanged();

    const auto cancelFlag = m_restoreCancel;
    auto future = QtConcurrent::run([this, srcPhys, targetPath, cancelFlag]() {
        const qint64 total = countFilesRecursive(srcPhys, *cancelFlag);
        qint64 copied = 0;
        QString err;
        const qint64 res = copyRecursiveWithProgress(
            srcPhys,
            targetPath,
            *cancelFlag,
            [this](int pct, const QString &fileName) {
                QMetaObject::invokeMethod(
                    this,
                    [this, pct, fileName]() {
                        m_restoreProgress = pct;
                        m_restoreStatus = tr("Copying %1...").arg(fileName);
                        emit restoreChanged();
                    },
                    Qt::QueuedConnection);
            },
            copied,
            total,
            err);

        QMetaObject::invokeMethod(
            this,
            [this, res, err, targetPath]() {
                m_restoreBusy = false;
                m_restoreLocker.reset();
                if (res >= 0) {
                    m_restoreProgress = 100;
                    m_restoreStatus = tr("Restored to %1").arg(targetPath);
                } else {
                    m_restoreProgress = 0;
                    m_restoreStatus = err;
                }
                emit restoreChanged();
            },
            Qt::QueuedConnection);
    });
    Q_UNUSED(future);
}

void Backend::cancelLocalRestore() {
    if (m_restoreCancel)
        m_restoreCancel->store(true);
}

void Backend::prepareRemoteRestore() {
    const QVariantMap sel = selectedEntry();
    if (sel.isEmpty() || m_currentRepoIndex < 0 || m_currentRepoIndex >= m_repos.size())
        return;

    const RepoEntry &repo = m_repos.at(m_currentRepoIndex);
    m_remoteSourcePhysicalPath = sel.value("physicalPath").toString();
    m_remoteSourceIsDir = sel.value("isDir").toBool();
    m_remoteSshTarget = repo.sshTarget;
    m_remoteUseSudo = repo.useSudo;
    m_remoteBackupSuffix = ".bak." + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");

    const QString logical = sel.value("path").toString();
    if (!repo.remoteBasePath.isEmpty()) {
        QString base = repo.remoteBasePath;
        if (base.endsWith('/'))
            base.chop(1);
        m_remoteDestPath = base + logical;
    } else {
        m_remoteDestPath = logical;
    }
    m_remoteDryRunOutput.clear();
    emit remoteRestoreChanged();

    if (!m_remoteSshTarget.isEmpty())
        runRemoteDryRun();
}

void Backend::runRemoteDryRun() {
    if (m_remoteSourcePhysicalPath.isEmpty() || m_remoteSshTarget.trimmed().isEmpty() || m_remoteDestPath.trimmed().isEmpty())
        return;
    m_remoteDryRunLoading = true;
    m_remoteDryRunOutput.clear();
    emit remoteRestoreChanged();

    m_restic->runRemoteRestore(m_remoteSourcePhysicalPath,
                               m_remoteSourceIsDir,
                               m_remoteSshTarget.trimmed(),
                               m_remoteDestPath.trimmed(),
                               m_remoteBackupSuffix,
                               m_remoteUseSudo,
                               true);
}

void Backend::executeRemoteRestore() {
    if (m_restoreBusy || m_remoteSourcePhysicalPath.isEmpty()
        || m_remoteSshTarget.trimmed().isEmpty() || m_remoteDestPath.trimmed().isEmpty())
        return;

    m_restoreBusy = true;
    m_restoreProgress = 50;
    m_restoreStatus = tr("Syncing to %1...").arg(m_remoteSshTarget);
    m_restoreLog.clear();
    m_restoreLocker = std::make_unique<QEventLoopLocker>();
    emit restoreChanged();

    m_restic->runRemoteRestore(m_remoteSourcePhysicalPath,
                               m_remoteSourceIsDir,
                               m_remoteSshTarget.trimmed(),
                               m_remoteDestPath.trimmed(),
                               m_remoteBackupSuffix,
                               m_remoteUseSudo,
                               false);
}

void Backend::cancelRemoteRestore() {
    m_restic->cancelRemoteRestore();
    if (m_remoteDryRunLoading) {
        m_remoteDryRunLoading = false;
        emit remoteRestoreChanged();
    }
    if (m_restoreBusy) {
        m_restoreBusy = false;
        m_restoreLocker.reset();
        m_restoreStatus = tr("Remote restore cancelled.");
        emit restoreChanged();
    }
}

void Backend::prepareCleanup() {
    if (m_currentRepoIndex >= 0 && m_currentRepoIndex < m_repos.size()) {
        const RepoEntry &repo = m_repos.at(m_currentRepoIndex);
        m_keepDaily = repo.keepDaily;
        m_keepWeekly = repo.keepWeekly;
        m_keepMonthly = repo.keepMonthly;
        m_keepYearly = repo.keepYearly;
    }
    m_cleanupLog.clear();
    m_cleanupError.clear();
    m_cleanupRepoLocked = false;
    m_cleanupProgress = -1;
    m_cleanupStageLabel.clear();
    m_cleanupStageText.clear();
    m_cleanupItems.clear();
    m_cleanupKeepCount = 0;
    m_cleanupRemoveCount = 0;
    m_cleanupDryRunReady = false;
    emit cleanupChanged();
    runCleanupDryRun();
}

void Backend::applyCleanupPreset(const QString &preset) {
    if (preset == "institutional") {
        m_keepDaily = 30;
        m_keepWeekly = 12;
        m_keepMonthly = 24;
        m_keepYearly = 10;
    } else if (preset == "balanced") {
        m_keepDaily = 14;
        m_keepWeekly = 8;
        m_keepMonthly = 12;
        m_keepYearly = 5;
    } else if (preset == "ultra") {
        m_keepDaily = 60;
        m_keepWeekly = 52;
        m_keepMonthly = 60;
        m_keepYearly = 10;
    }
    m_cleanupDryRunReady = false;
    emit cleanupChanged();
    runCleanupDryRun();
}

void Backend::runCleanupDryRun() {
    if (m_currentRepoIndex < 0 || m_currentRepoIndex >= m_repos.size())
        return;
    if (m_keepDaily + m_keepWeekly + m_keepMonthly + m_keepYearly <= 0) {
        m_cleanupDryRunLoading = false;
        m_cleanupDryRunReady = false;
        m_cleanupItems.clear();
        m_cleanupKeepCount = 0;
        m_cleanupRemoveCount = 0;
        m_cleanupError = tr("Set at least one retention rule greater than 0.");
        emit cleanupChanged();
        return;
    }

    m_cleanupError.clear();
    m_cleanupRepoLocked = false;
    m_cleanupProgress = -1;
    m_cleanupStageLabel.clear();
    m_cleanupStageText.clear();
    m_cleanupLog.clear();
    m_cleanupDryRunReady = false;

    if (m_demoMode) {
        m_cleanupItems.clear();
        int keep = 0;
        int remove = 0;
        for (int i = 0; i < m_snapshots.size(); ++i) {
            const SnapshotInfo &s = m_snapshots.at(i);
            const bool isKeep = (i < 2);
            if (isKeep)
                ++keep;
            else
                ++remove;
            m_cleanupItems.append(QVariantMap{
                {"action", isKeep ? "keep" : "remove"},
                {"shortId", s.shortId},
                {"timeIso", s.timeIso},
                {"displayDate", s.displayDate},
                {"hostname", s.hostname},
                {"reasons", i == 0 ? QStringLiteral("daily, weekly, monthly, yearly")
                                   : (i == 1 ? QStringLiteral("daily") : QString())},
            });
        }
        m_cleanupKeepCount = keep;
        m_cleanupRemoveCount = remove;
        m_cleanupDryRunLoading = false;
        m_cleanupDryRunReady = true;
        emit cleanupChanged();
        return;
    }

    m_cleanupDryRunLoading = true;
    emit cleanupChanged();
    m_restic->runForgetDryRun(m_repos.at(m_currentRepoIndex),
                              currentSessionPassword(),
                              m_keepDaily,
                              m_keepWeekly,
                              m_keepMonthly,
                              m_keepYearly);
}

void Backend::executeCleanup() {
    if (m_cleanupBusy || !m_cleanupDryRunReady || m_cleanupRemoveCount <= 0)
        return;
    if (m_keepDaily + m_keepWeekly + m_keepMonthly + m_keepYearly <= 0)
        return;
    if (m_currentRepoIndex < 0 || m_currentRepoIndex >= m_repos.size())
        return;

    // Persist retention policy for configured repositories
    m_repos[m_currentRepoIndex].keepDaily = m_keepDaily;
    m_repos[m_currentRepoIndex].keepWeekly = m_keepWeekly;
    m_repos[m_currentRepoIndex].keepMonthly = m_keepMonthly;
    m_repos[m_currentRepoIndex].keepYearly = m_keepYearly;

    if (!m_demoMode && !m_repos.at(m_currentRepoIndex).autoDiscovered) {
        QList<RepoEntry> persisted;
        for (const RepoEntry &r : m_repos) {
            if (!r.autoDiscovered)
                persisted.append(r);
        }
        RepoConfig::saveRepos(m_configPath, persisted);
    }

    m_cleanupBusy = true;
    m_cleanupRepoLocked = false;
    m_cleanupError.clear();
    m_cleanupProgress = -1;
    m_cleanupStageLabel = tr("Removing stale locks...");
    m_cleanupStageText = m_cleanupStageLabel;
    m_cleanupLog = tr("Removing stale locks (restic unlock)...");
    m_cleanupLocker = std::make_unique<QEventLoopLocker>();
    emit cleanupChanged();

    if (m_demoMode) {
        m_cleanupBusy = false;
        m_cleanupLocker.reset();
        m_cleanupProgress = 100;
        m_cleanupStageText = tr("Cleanup completed.");
        m_cleanupLog += "\n" + (m_cleanupPrune
                                    ? tr("Running restic forget --prune...")
                                    : tr("Running restic forget..."));
        m_cleanupLog += "\n" + tr("Cleanup completed.");
        emit cleanupChanged();
        return;
    }

    // Unmount FUSE before modifying repository locks/snapshots
    m_restic->unmountRepo();
    emit repoMountedChanged();
    setStatus(tr("Cleaning up old snapshots..."));

    m_pendingForgetAfterUnlock = true;
    m_restic->runUnlock(m_repos.at(m_currentRepoIndex), currentSessionPassword());
}

void Backend::unlockStaleLocks() {
    if (m_cleanupBusy || m_currentRepoIndex < 0 || m_currentRepoIndex >= m_repos.size())
        return;

    m_cleanupBusy = true;
    m_cleanupRepoLocked = false;
    m_cleanupError.clear();
    if (!m_cleanupLog.isEmpty())
        m_cleanupLog += '\n';
    m_cleanupLog += tr("Removing stale locks (restic unlock)...");
    m_cleanupLocker = std::make_unique<QEventLoopLocker>();
    emit cleanupChanged();

    if (m_demoMode) {
        m_cleanupBusy = false;
        m_cleanupLocker.reset();
        m_cleanupLog += "\n" + tr("Stale locks removed. You can now apply cleanup.");
        emit cleanupChanged();
        return;
    }

    m_restic->runUnlock(m_repos.at(m_currentRepoIndex), currentSessionPassword());
}

void Backend::cancelCleanup() {
    const bool wasBusy = m_cleanupBusy;
    m_restic->cancelCleanup();
    m_cleanupDryRunLoading = false;
    m_cleanupRepoLocked = false;
    m_pendingForgetAfterUnlock = false;
    if (wasBusy) {
        m_cleanupBusy = false;
        m_cleanupLocker.reset();
        m_cleanupError = tr("Cleanup cancelled.");
        emit cleanupChanged();
        if (!m_demoMode)
            openCurrentRepo();
    } else {
        emit cleanupChanged();
    }
}

void Backend::setLoading(bool loading) {
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void Backend::setStatus(const QString &msg) {
    if (m_statusMessage == msg)
        return;
    m_statusMessage = msg;
    emit statusMessageChanged();
}

void Backend::setError(const QString &msg) {
    m_errorMessage = msg;
    emit errorMessageChanged();
    if (!msg.isEmpty())
        setStatus(msg);
}
