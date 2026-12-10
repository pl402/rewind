#include "resticclient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtMath>

#include <algorithm>

namespace {

bool looksBinaryFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray sample = f.read(4096);
    return sample.contains('\0');
}

QString formatIsoToLocal(const QString &iso) {
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODateWithMs).toLocalTime();
    if (dt.isValid())
        return dt.toString("yyyy-MM-dd HH:mm:ss");
    const QDateTime dt2 = QDateTime::fromString(iso, Qt::ISODate).toLocalTime();
    return dt2.isValid() ? dt2.toString("yyyy-MM-dd HH:mm:ss") : iso;
}

} // namespace

QVariantMap SnapshotInfo::toVariantMap() const {
    return {
        {"id", id},
        {"shortId", shortId},
        {"timeIso", timeIso},
        {"displayDate", displayDate},
        {"hostname", hostname},
        {"username", username},
        {"paths", paths},
        {"tags", tags},
    };
}

ResticClient::ResticClient(QObject *parent) : QObject(parent) {
    m_mountWaitTimer.setInterval(120);
    connect(&m_mountWaitTimer, &QTimer::timeout, this, [this]() {
        if (m_mountPoint.isEmpty() || !m_mountProcess) {
            m_mountWaitTimer.stop();
            return;
        }
        if (QDir(m_mountPoint + "/ids").exists()) {
            m_mountWaitTimer.stop();
            m_mounted = true;
            emit mountReady(m_mountPoint);
            return;
        }
        if (++m_mountWaitTicks > 250) { // 30s timeout
            m_mountWaitTimer.stop();
            unmountRepo();
            emit mountFailed(-1, tr("Timed out waiting for restic mount."), false);
        }
    });
}

ResticClient::~ResticClient() {
    unmountRepo();
    cancelSearch();
    cancelRemoteRestore();
    cancelCleanup();

    auto stopProc = [this](QProcess *&proc) {
        if (!proc)
            return;
        QProcess *p = proc;
        proc = nullptr;
        p->disconnect(this);
        if (p->state() != QProcess::NotRunning) {
            p->kill();
            p->waitForFinished(1000);
        }
        delete p;
    };
    stopProc(m_snapshotsProcess);
    stopProc(m_diffProcess);
    stopProc(m_textDiffProcess);
}

void ResticClient::setBinaries(const QString &resticBin,
                               const QString &fusermountBin,
                               const QString &rsyncBin,
                               const QString &diffBin) {
    if (!resticBin.isEmpty())
        m_resticBin = resticBin;
    if (!fusermountBin.isEmpty())
        m_fusermountBin = fusermountBin;
    if (!rsyncBin.isEmpty())
        m_rsyncBin = rsyncBin;
    if (!diffBin.isEmpty())
        m_diffBin = diffBin;
}

void ResticClient::setMountedRootOverride(const QString &path) {
    m_mountedRootOverride = path;
    m_mounted = !path.isEmpty();
}

QString ResticClient::mountedRoot() const {
    if (!m_mountedRootOverride.isEmpty())
        return m_mountedRootOverride;
    return m_mounted ? m_mountPoint : QString();
}

bool ResticClient::isMounted() const {
    return !m_mountedRootOverride.isEmpty() || m_mounted;
}

QProcessEnvironment ResticClient::buildEnv(const RepoEntry &repo, const QString &sessionPassword) const {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("RESTIC_REPOSITORY", repo.repoPath);
    env.remove("RESTIC_PASSWORD");
    env.remove("RESTIC_PASSWORD_FILE");
    env.remove("RESTIC_PASSWORD_COMMAND");

    if (!sessionPassword.isEmpty()) {
        env.insert("RESTIC_PASSWORD", sessionPassword);
    } else if (!repo.passwordFile.isEmpty()) {
        env.insert("RESTIC_PASSWORD_FILE", repo.passwordFile);
    } else if (!repo.passwordCommand.isEmpty()) {
        env.insert("RESTIC_PASSWORD_COMMAND", repo.passwordCommand);
    }
    return env;
}

QProcessEnvironment ResticClient::buildCleanupEnv(const RepoEntry &repo,
                                                  const QString &sessionPassword,
                                                  bool lowImpact) const {
    QProcessEnvironment env = buildEnv(repo, sessionPassword);
    env.insert("RESTIC_PROGRESS_FPS", "1");
    if (lowImpact) {
        env.insert("GOMAXPROCS", "1");
        env.insert("GOMEMLIMIT", "512MiB");
        env.insert("GOGC", "25");
    }
    return env;
}

ResticClient::CommandSpec ResticClient::wrapLowImpact(const QString &program,
                                                      const QStringList &args,
                                                      bool lowImpact,
                                                      const QString &ioniceBin,
                                                      const QString &niceBin) {
    if (!lowImpact)
        return {program, args};

    const QString ionice = ioniceBin.isEmpty() ? QStandardPaths::findExecutable("ionice") : ioniceBin;
    const QString nice = niceBin.isEmpty() ? QStandardPaths::findExecutable("nice") : niceBin;

    QStringList wrappedArgs;
    if (!ionice.isEmpty() && !nice.isEmpty()) {
        wrappedArgs << "-c" << "3" << nice << "-n" << "19" << program << args;
        return {ionice, wrappedArgs};
    }
    if (!nice.isEmpty()) {
        wrappedArgs << "-n" << "19" << program << args;
        return {nice, wrappedArgs};
    }
    if (!ionice.isEmpty()) {
        wrappedArgs << "-c" << "3" << program << args;
        return {ionice, wrappedArgs};
    }
    return {program, args};
}

ResticClient::CleanupProgressInfo ResticClient::parseCleanupLine(const QString &line) {
    CleanupProgressInfo info;
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty())
        return info;

    const QString lower = trimmed.toLower();
    if (lower.contains("loading all snapshots") || lower.contains("finding data that is still in use"))
        info.stageKey = "analyzing";
    else if (lower.contains("searching used packs") || lower.contains("collecting packs"))
        info.stageKey = "scanning";
    else if (lower.contains("repacking packs"))
        info.stageKey = "repacking";
    else if (lower.contains("rebuilding index"))
        info.stageKey = "rebuilding";
    else if (lower.contains("removing") && lower.contains("old packs"))
        info.stageKey = "removing_packs";
    else if (lower.contains("running prune"))
        info.stageKey = "prune";

    static const QRegularExpression progRe("^\\[\\d+:\\d+\\]\\s+(\\d+(?:\\.\\d+)?)%\\s+(.*)$");
    const QRegularExpressionMatch m = progRe.match(trimmed);
    if (m.hasMatch()) {
        info.hasProgress = true;
        info.percent = qBound(0, qRound(m.captured(1).toDouble()), 100);
        info.detail = m.captured(2).trimmed();
    }
    return info;
}

QStringList ResticClient::buildRsyncArgs(const QString &localSourcePath,
                                         bool sourceIsDir,
                                         const QString &sshTarget,
                                         const QString &remoteDestPath,
                                         const QString &backupSuffix,
                                         bool useSudo,
                                         bool dryRun) {
    QStringList args;
    args << "-av" << "--itemize-changes" << "--backup";
    const QString suffix = backupSuffix.isEmpty() ? ".bak" : backupSuffix;
    args << ("--suffix=" + suffix);
    if (dryRun)
        args << "--dry-run";
    if (useSudo)
        args << "--rsync-path=sudo rsync";

    QString src = localSourcePath;
    if (sourceIsDir && !src.endsWith('/'))
        src += '/';

    QString dst = remoteDestPath;
    if (sourceIsDir && !dst.endsWith('/'))
        dst += '/';

    args << src << (sshTarget + ":" + dst);
    return args;
}

QStringList ResticClient::buildForgetArgs(int keepDaily,
                                          int keepWeekly,
                                          int keepMonthly,
                                          int keepYearly,
                                          bool prune,
                                          bool dryRun) {
    QStringList args{"forget"};
    if (dryRun)
        args << "--no-lock" << "--dry-run" << "--json";
    if (keepDaily > 0)
        args << "--keep-daily" << QString::number(keepDaily);
    if (keepWeekly > 0)
        args << "--keep-weekly" << QString::number(keepWeekly);
    if (keepMonthly > 0)
        args << "--keep-monthly" << QString::number(keepMonthly);
    if (keepYearly > 0)
        args << "--keep-yearly" << QString::number(keepYearly);
    if (!dryRun && prune)
        args << "--prune";
    if (!dryRun)
        args << "-v";
    return args;
}

void ResticClient::mountRepo(const RepoEntry &repo, const QString &sessionPassword) {
    if (!m_mountedRootOverride.isEmpty()) {
        m_mounted = true;
        emit mountReady(m_mountedRootOverride);
        return;
    }

    unmountRepo();

    QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty())
        runtimeDir = QDir::tempPath();
    const QString base = runtimeDir + "/rewind";
    QDir().mkpath(base);

    m_mountPoint = QString("%1/mount-%2-%3")
                       .arg(base)
                       .arg(QCoreApplication::applicationPid())
                       .arg(++m_mountSeq);
    QDir().mkpath(m_mountPoint);

    m_mounted = false;
    m_unmounting = false;
    m_mountWaitTicks = 0;

    m_mountProcess = new QProcess(this);
    m_mountProcess->setProcessEnvironment(buildEnv(repo, sessionPassword));
    m_mountProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_mountProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this](int exitCode, QProcess::ExitStatus) {
                m_mountWaitTimer.stop();
                const QString output = m_mountProcess ? QString::fromUtf8(m_mountProcess->readAll()).trimmed() : QString();
                if (m_mountProcess) {
                    m_mountProcess->deleteLater();
                    m_mountProcess = nullptr;
                }
                const bool wasUnmounting = m_unmounting;
                const bool wasMounted = m_mounted;
                m_mounted = false;
                m_unmounting = false;
                cleanupMountPoint();
                if (wasUnmounting) {
                    emit unmounted();
                } else if (!wasMounted) {
                    const bool authFailed = (exitCode == 12)
                        || output.contains("wrong password", Qt::CaseInsensitive)
                        || output.contains("no key found", Qt::CaseInsensitive);
                    emit mountFailed(exitCode,
                                     output.isEmpty() ? tr("restic mount exited with code %1").arg(exitCode) : output,
                                     authFailed);
                }
            });

    m_mountProcess->start(m_resticBin, {"mount", "--no-lock", "--path-template", "ids/%i", m_mountPoint});
    if (!m_mountProcess->waitForStarted(3000)) {
        const QString err = m_mountProcess->errorString();
        m_mountProcess->deleteLater();
        m_mountProcess = nullptr;
        cleanupMountPoint();
        emit mountFailed(-1, err, false);
        return;
    }
    m_mountProcess->closeWriteChannel();

    m_mountWaitTimer.start();
}

void ResticClient::unmountRepo() {
    m_mountWaitTimer.stop();
    if (!m_mountedRootOverride.isEmpty())
        return;

    m_unmounting = true;
    QProcess *proc = m_mountProcess;
    m_mountProcess = nullptr;
    if (proc) {
        proc->disconnect(this);
        if (proc->state() != QProcess::NotRunning) {
            proc->terminate();
            if (!proc->waitForFinished(1500)) {
                if (!m_mountPoint.isEmpty())
                    QProcess::execute(m_fusermountBin, {"-uz", m_mountPoint});
                proc->kill();
                proc->waitForFinished(1000);
            }
        }
        delete proc;
    } else if (!m_mountPoint.isEmpty() && QDir(m_mountPoint + "/ids").exists()) {
        QProcess::execute(m_fusermountBin, {"-uz", m_mountPoint});
    }

    m_mounted = false;
    m_unmounting = false;
    cleanupMountPoint();
}

void ResticClient::cleanupMountPoint() {
    if (!m_mountPoint.isEmpty()) {
        QDir().rmdir(m_mountPoint);
        m_mountPoint.clear();
    }
}

void ResticClient::fetchSnapshots(const RepoEntry &repo, const QString &sessionPassword) {
    if (m_snapshotsProcess) {
        m_snapshotsProcess->kill();
        m_snapshotsProcess->deleteLater();
        m_snapshotsProcess = nullptr;
    }

    m_snapshotsProcess = new QProcess(this);
    m_snapshotsProcess->setProcessEnvironment(buildEnv(repo, sessionPassword));

    connect(m_snapshotsProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this](int exitCode, QProcess::ExitStatus) {
                QProcess *proc = m_snapshotsProcess;
                m_snapshotsProcess = nullptr;
                if (!proc)
                    return;
                const QByteArray stdoutData = proc->readAllStandardOutput();
                const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();

                if (exitCode != 0) {
                    const bool authFailed = (exitCode == 12)
                        || stderrText.contains("wrong password", Qt::CaseInsensitive)
                        || stderrText.contains("no key found", Qt::CaseInsensitive);
                    emit snapshotsFailed(exitCode,
                                         stderrText.isEmpty() ? tr("restic snapshots failed (exit %1)").arg(exitCode) : stderrText,
                                         authFailed);
                    return;
                }

                const QJsonDocument doc = QJsonDocument::fromJson(stdoutData);
                QList<SnapshotInfo> list;
                if (doc.isArray()) {
                    for (const QJsonValue &v : doc.array()) {
                        if (!v.isObject())
                            continue;
                        const QJsonObject obj = v.toObject();
                        SnapshotInfo info;
                        info.id = obj.value("id").toString();
                        info.shortId = obj.value("short_id").toString();
                        if (info.shortId.isEmpty() && info.id.size() >= 8)
                            info.shortId = info.id.left(8);
                        info.timeIso = obj.value("time").toString();
                        info.displayDate = formatIsoToLocal(info.timeIso);
                        info.hostname = obj.value("hostname").toString();
                        info.username = obj.value("username").toString();
                        for (const QJsonValue &p : obj.value("paths").toArray())
                            info.paths << p.toString();
                        for (const QJsonValue &t : obj.value("tags").toArray())
                            info.tags << t.toString();
                        list.append(info);
                    }
                }
                std::sort(list.begin(), list.end(), [](const SnapshotInfo &a, const SnapshotInfo &b) {
                    return a.timeIso > b.timeIso;
                });
                emit snapshotsLoaded(list);
            });

    m_snapshotsProcess->start(m_resticBin, {"snapshots", "--no-lock", "--json"});
    m_snapshotsProcess->closeWriteChannel();
}

void ResticClient::searchFiles(const RepoEntry &repo,
                               const QString &sessionPassword,
                               const QString &query,
                               const QString &snapshotId) {
    cancelSearch();

    m_searchProcess = new QProcess(this);
    m_searchProcess->setProcessEnvironment(buildEnv(repo, sessionPassword));

    connect(m_searchProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this](int exitCode, QProcess::ExitStatus status) {
                QProcess *proc = m_searchProcess;
                m_searchProcess = nullptr;
                if (!proc)
                    return;
                const QByteArray stdoutData = proc->readAllStandardOutput();
                const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();

                if (status == QProcess::CrashExit)
                    return;
                if (exitCode != 0) {
                    emit searchFailed(stderrText.isEmpty() ? tr("Search failed (exit %1)").arg(exitCode) : stderrText);
                    return;
                }

                QVariantList results;
                auto appendMatches = [&results](const QJsonObject &group) {
                    const QString snapId = group.value("snapshot").toString();
                    const QString shortId = snapId.left(8);
                    for (const QJsonValue &mv : group.value("matches").toArray()) {
                        if (!mv.isObject())
                            continue;
                        const QJsonObject m = mv.toObject();
                        const QString fullPath = m.value("path").toString();
                        const QFileInfo fi(fullPath);
                        results.append(QVariantMap{
                            {"snapshotId", snapId},
                            {"snapshotShortId", shortId},
                            {"path", fullPath},
                            {"name", fi.fileName().isEmpty() ? fullPath : fi.fileName()},
                            {"parentDir", fi.path()},
                            {"isDir", m.value("type").toString() == "dir"},
                            {"size", m.value("size").toVariant().toLongLong()},
                        });
                    }
                };

                const QJsonDocument doc = QJsonDocument::fromJson(stdoutData);
                if (doc.isArray()) {
                    for (const QJsonValue &v : doc.array()) {
                        if (v.isObject())
                            appendMatches(v.toObject());
                    }
                } else {
                    const QList<QByteArray> lines = stdoutData.split('\n');
                    for (const QByteArray &line : lines) {
                        const QByteArray trimmed = line.trimmed();
                        if (trimmed.isEmpty())
                            continue;
                        const QJsonDocument lineDoc = QJsonDocument::fromJson(trimmed);
                        if (lineDoc.isObject())
                            appendMatches(lineDoc.object());
                    }
                }
                emit searchFinished(results);
            });

    QStringList args{"find", "--no-lock", "--json"};
    if (!snapshotId.isEmpty())
        args << "--snapshot" << snapshotId;
    QString pattern = query.trimmed();
    if (!pattern.contains('*') && !pattern.contains('?'))
        pattern = "*" + pattern + "*";
    args << pattern;

    m_searchProcess->start(m_resticBin, args);
    m_searchProcess->closeWriteChannel();
}

void ResticClient::cancelSearch() {
    QProcess *proc = m_searchProcess;
    m_searchProcess = nullptr;
    if (proc) {
        proc->disconnect(this);
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->waitForFinished(1000);
        }
        delete proc;
    }
}

void ResticClient::diffSnapshots(const RepoEntry &repo,
                                 const QString &sessionPassword,
                                 const QString &snapA,
                                 const QString &snapB) {
    if (m_diffProcess) {
        m_diffProcess->kill();
        m_diffProcess->deleteLater();
        m_diffProcess = nullptr;
    }

    m_diffProcess = new QProcess(this);
    m_diffProcess->setProcessEnvironment(buildEnv(repo, sessionPassword));

    connect(m_diffProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this](int exitCode, QProcess::ExitStatus) {
                QProcess *proc = m_diffProcess;
                m_diffProcess = nullptr;
                if (!proc)
                    return;
                const QByteArray stdoutData = proc->readAllStandardOutput();
                const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();

                if (exitCode != 0) {
                    emit diffFailed(stderrText.isEmpty() ? tr("Diff failed (exit %1)").arg(exitCode) : stderrText);
                    return;
                }

                QVariantList entries;
                QString summary;
                const QList<QByteArray> lines = stdoutData.split('\n');
                for (const QByteArray &line : lines) {
                    const QByteArray trimmed = line.trimmed();
                    if (trimmed.isEmpty())
                        continue;
                    const QJsonDocument doc = QJsonDocument::fromJson(trimmed);
                    if (!doc.isObject())
                        continue;
                    const QJsonObject obj = doc.object();
                    const QString msgType = obj.value("message_type").toString();
                    if (msgType == "change") {
                        entries.append(QVariantMap{
                            {"path", obj.value("path").toString()},
                            {"modifier", obj.value("modifier").toString()},
                        });
                    } else if (msgType == "statistics") {
                        const int added = obj.value("added").toObject().value("files").toInt();
                        const int removed = obj.value("removed").toObject().value("files").toInt();
                        const int changed = obj.value("changed_files").toInt();
                        summary = tr("Added: %1, Modified: %2, Removed: %3")
                                      .arg(added)
                                      .arg(changed)
                                      .arg(removed);
                    }
                }
                emit diffFinished(entries, summary);
            });

    m_diffProcess->start(m_resticBin, {"diff", "--no-lock", "--json", snapA, snapB});
    m_diffProcess->closeWriteChannel();
}

void ResticClient::runTextDiff(const QString &pathA, const QString &pathB) {
    if (m_textDiffProcess) {
        m_textDiffProcess->kill();
        m_textDiffProcess->deleteLater();
        m_textDiffProcess = nullptr;
    }

    if (looksBinaryFile(pathA) || looksBinaryFile(pathB)) {
        emit textDiffFinished(tr("Binary files differ (text diff unavailable)."));
        return;
    }

    m_textDiffProcess = new QProcess(this);
    connect(m_textDiffProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this](int, QProcess::ExitStatus) {
                QProcess *proc = m_textDiffProcess;
                m_textDiffProcess = nullptr;
                if (!proc)
                    return;
                QByteArray out = proc->readAllStandardOutput();
                const QByteArray err = proc->readAllStandardError();
                proc->deleteLater();
                constexpr int kMaxDiffBytes = 512 * 1024;
                if (out.size() > kMaxDiffBytes) {
                    out = out.left(kMaxDiffBytes) + "\n... [truncated]";
                }
                QString text = QString::fromUtf8(out);
                if (text.isEmpty() && !err.isEmpty())
                    text = QString::fromUtf8(err);
                if (text.isEmpty())
                    text = tr("No textual differences.");
                emit textDiffFinished(text);
            });

    m_textDiffProcess->start(m_diffBin, {"-u", pathA, pathB});
}

void ResticClient::runRemoteRestore(const QString &localSourcePath,
                                    bool sourceIsDir,
                                    const QString &sshTarget,
                                    const QString &remoteDestPath,
                                    const QString &backupSuffix,
                                    bool useSudo,
                                    bool dryRun) {
    cancelRemoteRestore();

    m_rsyncProcess = new QProcess(this);
    m_rsyncProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_rsyncProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (!m_rsyncProcess)
            return;
        while (m_rsyncProcess->canReadLine()) {
            const QString line = QString::fromUtf8(m_rsyncProcess->readLine()).trimmed();
            if (!line.isEmpty())
                emit remoteRestoreOutput(line);
        }
    });

    connect(m_rsyncProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this, dryRun](int exitCode, QProcess::ExitStatus status) {
                QProcess *proc = m_rsyncProcess;
                m_rsyncProcess = nullptr;
                if (!proc)
                    return;
                const QString rest = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
                if (!rest.isEmpty())
                    emit remoteRestoreOutput(rest);
                proc->deleteLater();
                const bool ok = (status == QProcess::NormalExit && exitCode == 0);
                emit remoteRestoreFinished(dryRun,
                                           ok,
                                           ok ? QString() : tr("rsync exited with code %1").arg(exitCode));
            });

    const QStringList args = buildRsyncArgs(localSourcePath,
                                            sourceIsDir,
                                            sshTarget,
                                            remoteDestPath,
                                            backupSuffix,
                                            useSudo,
                                            dryRun);
    m_rsyncProcess->start(m_rsyncBin, args);
}

void ResticClient::cancelRemoteRestore() {
    QProcess *proc = m_rsyncProcess;
    m_rsyncProcess = nullptr;
    if (proc) {
        proc->disconnect(this);
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->waitForFinished(1000);
        }
        delete proc;
    }
}

void ResticClient::runForgetDryRun(const RepoEntry &repo,
                                   const QString &sessionPassword,
                                   int keepDaily,
                                   int keepWeekly,
                                   int keepMonthly,
                                   int keepYearly) {
    cancelCleanup();

    m_forgetDryRunProcess = new QProcess(this);
    m_forgetDryRunProcess->setProcessEnvironment(buildEnv(repo, sessionPassword));

    connect(m_forgetDryRunProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this](int exitCode, QProcess::ExitStatus status) {
                QProcess *proc = m_forgetDryRunProcess;
                m_forgetDryRunProcess = nullptr;
                if (!proc)
                    return;
                const QByteArray stdoutData = proc->readAllStandardOutput();
                const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();

                if (status == QProcess::CrashExit)
                    return;
                if (exitCode != 0) {
                    emit forgetDryRunFinished(
                        {}, 0, 0, stderrText.isEmpty() ? tr("restic forget failed (exit %1)").arg(exitCode) : stderrText);
                    return;
                }

                QVariantList items;
                int keepCount = 0;
                int removeCount = 0;

                const QJsonDocument doc = QJsonDocument::fromJson(stdoutData);
                if (doc.isArray()) {
                    for (const QJsonValue &gv : doc.array()) {
                        if (!gv.isObject())
                            continue;
                        const QJsonObject group = gv.toObject();
                        QHash<QString, QStringList> reasonMap;
                        for (const QJsonValue &rv : group.value("reasons").toArray()) {
                            if (!rv.isObject())
                                continue;
                            const QJsonObject rObj = rv.toObject();
                            const QString sid = rObj.value("snapshot").toObject().value("short_id").toString();
                            QStringList matches;
                            for (const QJsonValue &mv : rObj.value("matches").toArray())
                                matches << mv.toString();
                            if (!sid.isEmpty() && !matches.isEmpty())
                                reasonMap[sid] << matches;
                        }

                        auto appendArray = [&](const QJsonArray &arr, const QString &action) {
                            for (const QJsonValue &sv : arr) {
                                if (!sv.isObject())
                                    continue;
                                const QJsonObject s = sv.toObject();
                                QString shortId = s.value("short_id").toString();
                                const QString id = s.value("id").toString();
                                if (shortId.isEmpty() && id.size() >= 8)
                                    shortId = id.left(8);
                                const QString timeIso = s.value("time").toString();
                                QStringList reasons = reasonMap.value(shortId);
                                reasons.removeDuplicates();
                                items.append(QVariantMap{
                                    {"action", action},
                                    {"shortId", shortId},
                                    {"timeIso", timeIso},
                                    {"displayDate", formatIsoToLocal(timeIso)},
                                    {"hostname", s.value("hostname").toString()},
                                    {"reasons", reasons.join(", ")},
                                });
                                if (action == "keep")
                                    ++keepCount;
                                else
                                    ++removeCount;
                            }
                        };

                        appendArray(group.value("keep").toArray(), "keep");
                        appendArray(group.value("remove").toArray(), "remove");
                    }
                }

                std::sort(items.begin(), items.end(), [](const QVariant &va, const QVariant &vb) {
                    return va.toMap().value("timeIso").toString() > vb.toMap().value("timeIso").toString();
                });

                emit forgetDryRunFinished(items, keepCount, removeCount, QString());
            });

    m_forgetDryRunProcess->start(
        m_resticBin,
        buildForgetArgs(keepDaily, keepWeekly, keepMonthly, keepYearly, false, true));
    m_forgetDryRunProcess->closeWriteChannel();
}

void ResticClient::runForgetExecute(const RepoEntry &repo,
                                    const QString &sessionPassword,
                                    int keepDaily,
                                    int keepWeekly,
                                    int keepMonthly,
                                    int keepYearly,
                                    bool prune,
                                    bool lowImpact) {
    cancelCleanup();
    m_cleanupReadBuf.clear();

    m_cleanupProcess = new QProcess(this);
    m_cleanupProcess->setProcessEnvironment(buildCleanupEnv(repo, sessionPassword, lowImpact));
    m_cleanupProcess->setProcessChannelMode(QProcess::MergedChannels);

    auto processChunk = [this](const QByteArray &chunk) {
        m_cleanupReadBuf.append(chunk);
        qsizetype start = 0;
        for (qsizetype i = 0; i < m_cleanupReadBuf.size(); ++i) {
            const char ch = m_cleanupReadBuf.at(i);
            if (ch == '\n' || ch == '\r') {
                const QString line = QString::fromUtf8(m_cleanupReadBuf.mid(start, i - start)).trimmed();
                start = i + 1;
                if (line.isEmpty())
                    continue;
                const CleanupProgressInfo info = parseCleanupLine(line);
                if (info.hasProgress) {
                    emit cleanupProgress(info.percent, info.detail, info.stageKey);
                    if (info.percent == 100)
                        emit cleanupOutput(line);
                } else {
                    if (!info.stageKey.isEmpty())
                        emit cleanupProgress(-1, QString(), info.stageKey);
                    emit cleanupOutput(line);
                }
            }
        }
        if (start > 0)
            m_cleanupReadBuf.remove(0, start);
    };

    connect(m_cleanupProcess, &QProcess::readyReadStandardOutput, this, [this, processChunk]() mutable {
        if (!m_cleanupProcess)
            return;
        processChunk(m_cleanupProcess->readAllStandardOutput());
    });

    connect(m_cleanupProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this, processChunk](int exitCode, QProcess::ExitStatus status) mutable {
                QProcess *proc = m_cleanupProcess;
                m_cleanupProcess = nullptr;
                if (!proc)
                    return;
                processChunk(proc->readAllStandardOutput());
                const QString tail = QString::fromUtf8(m_cleanupReadBuf).trimmed();
                m_cleanupReadBuf.clear();
                if (!tail.isEmpty())
                    emit cleanupOutput(tail);
                proc->deleteLater();
                const bool ok = (status == QProcess::NormalExit && exitCode == 0);
                emit cleanupFinished(ok,
                                     exitCode,
                                     ok ? QString() : tr("restic forget failed (exit %1)").arg(exitCode));
            });

    const CommandSpec cmd = wrapLowImpact(
        m_resticBin,
        buildForgetArgs(keepDaily, keepWeekly, keepMonthly, keepYearly, prune, false),
        lowImpact);
    m_cleanupProcess->start(cmd.program, cmd.args);
    m_cleanupProcess->closeWriteChannel();
}

void ResticClient::runUnlock(const RepoEntry &repo, const QString &sessionPassword) {
    cancelCleanup();

    m_cleanupProcess = new QProcess(this);
    m_cleanupProcess->setProcessEnvironment(buildEnv(repo, sessionPassword));
    m_cleanupProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_cleanupProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (!m_cleanupProcess)
            return;
        while (m_cleanupProcess->canReadLine()) {
            const QString line = QString::fromUtf8(m_cleanupProcess->readLine()).trimmed();
            if (!line.isEmpty())
                emit cleanupOutput(line);
        }
    });

    connect(m_cleanupProcess,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this](int exitCode, QProcess::ExitStatus status) {
                QProcess *proc = m_cleanupProcess;
                m_cleanupProcess = nullptr;
                if (!proc)
                    return;
                const QString rest = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
                if (!rest.isEmpty())
                    emit cleanupOutput(rest);
                proc->deleteLater();
                const bool ok = (status == QProcess::NormalExit && exitCode == 0);
                emit unlockFinished(ok, ok ? QString() : tr("restic unlock failed (exit %1)").arg(exitCode));
            });

    // Only removes stale locks; never passes --remove-all
    m_cleanupProcess->start(m_resticBin, {"unlock", "-v"});
    m_cleanupProcess->closeWriteChannel();
}

void ResticClient::cancelCleanup() {
    auto stop = [this](QProcess *&proc) {
        QProcess *p = proc;
        proc = nullptr;
        if (p) {
            p->disconnect(this);
            if (p->state() != QProcess::NotRunning) {
                p->kill();
                p->waitForFinished(1000);
            }
            delete p;
        }
    };
    stop(m_forgetDryRunProcess);
    stop(m_cleanupProcess);
}
