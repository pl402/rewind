#pragma once

#include "filepicker.h"
#include "repoconfig.h"
#include "resticclient.h"

#include <QEventLoopLocker>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <memory>

class Backend : public QObject {
    Q_OBJECT

    // Repositories & mount status
    Q_PROPERTY(QVariantList repos READ repos NOTIFY reposChanged)
    Q_PROPERTY(int currentRepoIndex READ currentRepoIndex NOTIFY currentRepoChanged)
    Q_PROPERTY(QString currentRepoName READ currentRepoName NOTIFY currentRepoChanged)
    Q_PROPERTY(bool backupDiskMounted READ backupDiskMounted NOTIFY backupDiskMountedChanged)
    Q_PROPERTY(bool repoMounted READ repoMounted NOTIFY repoMountedChanged)
    Q_PROPERTY(bool needsPassword READ needsPassword NOTIFY needsPasswordChanged)
    Q_PROPERTY(QString passwordError READ passwordError NOTIFY passwordErrorChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)

    // Snapshots timeline
    Q_PROPERTY(QVariantList snapshots READ snapshots NOTIFY snapshotsChanged)
    Q_PROPERTY(int currentSnapshotIndex READ currentSnapshotIndex NOTIFY currentSnapshotChanged)
    Q_PROPERTY(QString currentSnapshotShortId READ currentSnapshotShortId NOTIFY currentSnapshotChanged)
    Q_PROPERTY(QString currentSnapshotDate READ currentSnapshotDate NOTIFY currentSnapshotChanged)
    Q_PROPERTY(bool hasOlderSnapshot READ hasOlderSnapshot NOTIFY currentSnapshotChanged)
    Q_PROPERTY(bool hasNewerSnapshot READ hasNewerSnapshot NOTIFY currentSnapshotChanged)

    // File browser
    Q_PROPERTY(QString currentPath READ currentPath NOTIFY currentPathChanged)
    Q_PROPERTY(QVariantList breadcrumbs READ breadcrumbs NOTIFY currentPathChanged)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    Q_PROPERTY(bool pathMissingInSnapshot READ pathMissingInSnapshot NOTIFY entriesChanged)
    Q_PROPERTY(QString nearestExistingParent READ nearestExistingParent NOTIFY entriesChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
    Q_PROPERTY(QString sortBy READ sortBy WRITE setSortBy NOTIFY sortChanged)
    Q_PROPERTY(bool sortDescending READ sortDescending WRITE setSortDescending NOTIFY sortChanged)
    Q_PROPERTY(int selectedEntryIndex READ selectedEntryIndex WRITE setSelectedEntryIndex NOTIFY selectedEntryChanged)
    Q_PROPERTY(QVariantMap selectedEntry READ selectedEntry NOTIFY selectedEntryChanged)

    // Quick Preview
    Q_PROPERTY(bool previewOpen READ previewOpen NOTIFY previewChanged)
    Q_PROPERTY(QString previewKind READ previewKind NOTIFY previewChanged)
    Q_PROPERTY(QString previewText READ previewText NOTIFY previewChanged)
    Q_PROPERTY(QString previewImageUrl READ previewImageUrl NOTIFY previewChanged)
    Q_PROPERTY(bool previewTruncated READ previewTruncated NOTIFY previewChanged)
    Q_PROPERTY(QVariantMap previewMeta READ previewMeta NOTIFY previewChanged)

    // File Version History
    Q_PROPERTY(bool historyOpen READ historyOpen NOTIFY historyChanged)
    Q_PROPERTY(bool historyLoading READ historyLoading NOTIFY historyChanged)
    Q_PROPERTY(QString historyTargetPath READ historyTargetPath NOTIFY historyChanged)
    Q_PROPERTY(QVariantList fileHistory READ fileHistory NOTIFY historyChanged)

    // Global Search
    Q_PROPERTY(bool searchLoading READ searchLoading NOTIFY searchChanged)
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchChanged)
    Q_PROPERTY(QString searchError READ searchError NOTIFY searchChanged)

    // Compare / Diff
    Q_PROPERTY(bool diffLoading READ diffLoading NOTIFY diffChanged)
    Q_PROPERTY(int compareSnapshotIndex READ compareSnapshotIndex NOTIFY diffChanged)
    Q_PROPERTY(QVariantList diffEntries READ diffEntries NOTIFY diffChanged)
    Q_PROPERTY(QString diffSummary READ diffSummary NOTIFY diffChanged)
    Q_PROPERTY(QString fileDiffPath READ fileDiffPath NOTIFY fileDiffChanged)
    Q_PROPERTY(QString fileDiffText READ fileDiffText NOTIFY fileDiffChanged)

    // Restore (Local & Remote)
    Q_PROPERTY(bool restoreBusy READ restoreBusy NOTIFY restoreChanged)
    Q_PROPERTY(int restoreProgress READ restoreProgress NOTIFY restoreChanged)
    Q_PROPERTY(QString restoreStatus READ restoreStatus NOTIFY restoreChanged)
    Q_PROPERTY(QString restoreLog READ restoreLog NOTIFY restoreChanged)
    Q_PROPERTY(bool remoteDryRunLoading READ remoteDryRunLoading NOTIFY remoteRestoreChanged)
    Q_PROPERTY(QString remoteDryRunOutput READ remoteDryRunOutput NOTIFY remoteRestoreChanged)
    Q_PROPERTY(QString remoteSshTarget READ remoteSshTarget WRITE setRemoteSshTarget NOTIFY remoteRestoreChanged)
    Q_PROPERTY(QString remoteDestPath READ remoteDestPath WRITE setRemoteDestPath NOTIFY remoteRestoreChanged)
    Q_PROPERTY(bool remoteUseSudo READ remoteUseSudo WRITE setRemoteUseSudo NOTIFY remoteRestoreChanged)
    Q_PROPERTY(QString remoteBackupSuffix READ remoteBackupSuffix NOTIFY remoteRestoreChanged)

    // Retention & Cleanup
    Q_PROPERTY(int keepDaily READ keepDaily WRITE setKeepDaily NOTIFY cleanupChanged)
    Q_PROPERTY(int keepWeekly READ keepWeekly WRITE setKeepWeekly NOTIFY cleanupChanged)
    Q_PROPERTY(int keepMonthly READ keepMonthly WRITE setKeepMonthly NOTIFY cleanupChanged)
    Q_PROPERTY(int keepYearly READ keepYearly WRITE setKeepYearly NOTIFY cleanupChanged)
    Q_PROPERTY(bool cleanupPrune READ cleanupPrune WRITE setCleanupPrune NOTIFY cleanupChanged)
    Q_PROPERTY(bool cleanupLowImpact READ cleanupLowImpact WRITE setCleanupLowImpact NOTIFY cleanupChanged)
    Q_PROPERTY(bool cleanupDryRunLoading READ cleanupDryRunLoading NOTIFY cleanupChanged)
    Q_PROPERTY(bool cleanupDryRunReady READ cleanupDryRunReady NOTIFY cleanupChanged)
    Q_PROPERTY(bool cleanupBusy READ cleanupBusy NOTIFY cleanupChanged)
    Q_PROPERTY(bool cleanupRepoLocked READ cleanupRepoLocked NOTIFY cleanupChanged)
    Q_PROPERTY(int cleanupProgress READ cleanupProgress NOTIFY cleanupChanged)
    Q_PROPERTY(QString cleanupStageText READ cleanupStageText NOTIFY cleanupChanged)
    Q_PROPERTY(int cleanupKeepCount READ cleanupKeepCount NOTIFY cleanupChanged)
    Q_PROPERTY(int cleanupRemoveCount READ cleanupRemoveCount NOTIFY cleanupChanged)
    Q_PROPERTY(QVariantList cleanupItems READ cleanupItems NOTIFY cleanupChanged)
    Q_PROPERTY(QString cleanupLog READ cleanupLog NOTIFY cleanupChanged)
    Q_PROPERTY(QString cleanupError READ cleanupError NOTIFY cleanupChanged)

public:
    explicit Backend(const QString &configPath = QString(),
                     const QString &backupRoot = QString(),
                     FilePicker *filePicker = nullptr,
                     QObject *parent = nullptr);
    ~Backend() override;

    // For tests & --demo
    ResticClient *resticClient() const { return m_restic; }
    void setDemoState(const QString &mountedRoot,
                      const QList<RepoEntry> &repos,
                      const QList<SnapshotInfo> &snapshots,
                      bool demoMode = false);

    // Property getters
    QVariantList repos() const;
    int currentRepoIndex() const { return m_currentRepoIndex; }
    QString currentRepoName() const;
    bool backupDiskMounted() const { return m_backupDiskMounted; }
    bool repoMounted() const { return m_restic->isMounted(); }
    bool needsPassword() const { return m_needsPassword; }
    QString passwordError() const { return m_passwordError; }
    bool loading() const { return m_loading; }
    QString statusMessage() const { return m_statusMessage; }
    QString errorMessage() const { return m_errorMessage; }

    QVariantList snapshots() const;
    int currentSnapshotIndex() const { return m_currentSnapshotIndex; }
    QString currentSnapshotShortId() const;
    QString currentSnapshotDate() const;
    bool hasOlderSnapshot() const;
    bool hasNewerSnapshot() const;

    QString currentPath() const { return m_currentPath; }
    QVariantList breadcrumbs() const;
    QVariantList entries() const { return m_filteredEntries; }
    bool pathMissingInSnapshot() const { return m_pathMissingInSnapshot; }
    QString nearestExistingParent() const { return m_nearestExistingParent; }
    QString filterText() const { return m_filterText; }
    QString sortBy() const { return m_sortBy; }
    bool sortDescending() const { return m_sortDescending; }
    int selectedEntryIndex() const { return m_selectedEntryIndex; }
    QVariantMap selectedEntry() const;

    bool previewOpen() const { return m_previewOpen; }
    QString previewKind() const { return m_previewKind; }
    QString previewText() const { return m_previewText; }
    QString previewImageUrl() const { return m_previewImageUrl; }
    bool previewTruncated() const { return m_previewTruncated; }
    QVariantMap previewMeta() const { return m_previewMeta; }

    bool historyOpen() const { return m_historyOpen; }
    bool historyLoading() const { return m_historyLoading; }
    QString historyTargetPath() const { return m_historyTargetPath; }
    QVariantList fileHistory() const { return m_fileHistory; }

    bool searchLoading() const { return m_searchLoading; }
    QVariantList searchResults() const { return m_searchResults; }
    QString searchError() const { return m_searchError; }

    bool diffLoading() const { return m_diffLoading; }
    int compareSnapshotIndex() const { return m_compareSnapshotIndex; }
    QVariantList diffEntries() const { return m_diffEntries; }
    QString diffSummary() const { return m_diffSummary; }
    QString fileDiffPath() const { return m_fileDiffPath; }
    QString fileDiffText() const { return m_fileDiffText; }

    bool restoreBusy() const { return m_restoreBusy; }
    int restoreProgress() const { return m_restoreProgress; }
    QString restoreStatus() const { return m_restoreStatus; }
    QString restoreLog() const { return m_restoreLog; }
    bool remoteDryRunLoading() const { return m_remoteDryRunLoading; }
    QString remoteDryRunOutput() const { return m_remoteDryRunOutput; }
    QString remoteSshTarget() const { return m_remoteSshTarget; }
    QString remoteDestPath() const { return m_remoteDestPath; }
    bool remoteUseSudo() const { return m_remoteUseSudo; }
    QString remoteBackupSuffix() const { return m_remoteBackupSuffix; }

    int keepDaily() const { return m_keepDaily; }
    int keepWeekly() const { return m_keepWeekly; }
    int keepMonthly() const { return m_keepMonthly; }
    int keepYearly() const { return m_keepYearly; }
    bool cleanupPrune() const { return m_cleanupPrune; }
    bool cleanupLowImpact() const { return m_cleanupLowImpact; }
    bool cleanupDryRunLoading() const { return m_cleanupDryRunLoading; }
    bool cleanupDryRunReady() const { return m_cleanupDryRunReady; }
    bool cleanupBusy() const { return m_cleanupBusy; }
    bool cleanupRepoLocked() const { return m_cleanupRepoLocked; }
    int cleanupProgress() const { return m_cleanupProgress; }
    QString cleanupStageText() const { return m_cleanupStageText; }
    int cleanupKeepCount() const { return m_cleanupKeepCount; }
    int cleanupRemoveCount() const { return m_cleanupRemoveCount; }
    QVariantList cleanupItems() const { return m_cleanupItems; }
    QString cleanupLog() const { return m_cleanupLog; }
    QString cleanupError() const { return m_cleanupError; }

    // Property setters
    void setFilterText(const QString &text);
    void setSortBy(const QString &sortBy);
    void setSortDescending(bool desc);
    void setSelectedEntryIndex(int index);
    void setRemoteSshTarget(const QString &target);
    void setRemoteDestPath(const QString &path);
    void setRemoteUseSudo(bool useSudo);

    void setKeepDaily(int value);
    void setKeepWeekly(int value);
    void setKeepMonthly(int value);
    void setKeepYearly(int value);
    void setCleanupPrune(bool prune);
    void setCleanupLowImpact(bool lowImpact);

    // Invokable actions
    Q_INVOKABLE void refreshRepos();
    Q_INVOKABLE void selectRepo(int index);
    Q_INVOKABLE void unlockWithPassword(const QString &password);
    Q_INVOKABLE void addOrUpdateRepo(const QVariantMap &repoMap, int editIndex = -1);
    Q_INVOKABLE void removeRepo(int index);

    Q_INVOKABLE void selectSnapshot(int index);
    Q_INVOKABLE void stepOlderSnapshot();
    Q_INVOKABLE void stepNewerSnapshot();

    Q_INVOKABLE void navigateTo(const QString &path);
    Q_INVOKABLE void activateSelected();
    Q_INVOKABLE void navigateUp();
    Q_INVOKABLE void jumpToNearestParent();
    Q_INVOKABLE void toggleSort(const QString &field);

    Q_INVOKABLE void togglePreview();
    Q_INVOKABLE void closePreview();
    Q_INVOKABLE void openExternally();

    Q_INVOKABLE void toggleHistory();
    Q_INVOKABLE void loadFileHistory(const QString &logicalPath);
    Q_INVOKABLE void jumpToSnapshotAndPath(const QString &shortId, const QString &logicalPath);

    Q_INVOKABLE void runGlobalSearch(const QString &query, bool allSnapshots);
    Q_INVOKABLE void cancelGlobalSearch();
    Q_INVOKABLE void openSearchResult(const QString &snapshotShortId, const QString &logicalPath, bool isDir);

    Q_INVOKABLE void compareWithSnapshot(int otherSnapshotIndex);
    Q_INVOKABLE void inspectDiffEntry(const QString &logicalPath);

    Q_INVOKABLE void restoreSelectedLocally();
    Q_INVOKABLE void restorePathLocallyTo(const QString &logicalPath, const QString &destDir);
    Q_INVOKABLE void cancelLocalRestore();

    Q_INVOKABLE void prepareRemoteRestore();
    Q_INVOKABLE void runRemoteDryRun();
    Q_INVOKABLE void executeRemoteRestore();
    Q_INVOKABLE void cancelRemoteRestore();

    Q_INVOKABLE void prepareCleanup();
    Q_INVOKABLE void applyCleanupPreset(const QString &preset);
    Q_INVOKABLE void runCleanupDryRun();
    Q_INVOKABLE void executeCleanup();
    Q_INVOKABLE void unlockStaleLocks();
    Q_INVOKABLE void cancelCleanup();

signals:
    void reposChanged();
    void currentRepoChanged();
    void backupDiskMountedChanged();
    void repoMountedChanged();
    void needsPasswordChanged();
    void passwordErrorChanged();
    void loadingChanged();
    void statusMessageChanged();
    void errorMessageChanged();

    void snapshotsChanged();
    void currentSnapshotChanged();

    void currentPathChanged();
    void entriesChanged();
    void filterTextChanged();
    void sortChanged();
    void selectedEntryChanged();

    void previewChanged();
    void historyChanged();
    void searchChanged();
    void diffChanged();
    void fileDiffChanged();
    void restoreChanged();
    void remoteRestoreChanged();
    void cleanupChanged();

private:
    void rearmDiskWatcher();
    void openCurrentRepo();
    QString currentSessionPassword() const;
    QString snapshotRootPath(const QString &shortId) const;
    QString resolvePhysicalPath(const QString &shortId, const QString &logicalPath) const;
    void reloadCurrentDirectory(const QString &preferredSelectionName = QString());
    void applyFilterAndSort(const QString &preferredSelectionName = QString());
    void refreshPreviewForSelection();
    void setLoading(bool loading);
    void setStatus(const QString &msg);
    void setError(const QString &msg);

    QString m_configPath;
    QString m_backupRoot;
    FilePicker *m_filePicker = nullptr;
    ResticClient *m_restic = nullptr;
    QFileSystemWatcher m_diskWatcher;
    bool m_demoMode = false;

    QList<RepoEntry> m_repos;
    int m_currentRepoIndex = -1;
    QHash<QString, QString> m_sessionPasswords;
    bool m_backupDiskMounted = false;
    bool m_needsPassword = false;
    QString m_passwordError;
    bool m_loading = false;
    QString m_statusMessage;
    QString m_errorMessage;

    QList<SnapshotInfo> m_snapshots;
    int m_currentSnapshotIndex = -1;

    QString m_currentPath = "/";
    QVariantList m_allEntries;
    QVariantList m_filteredEntries;
    bool m_pathMissingInSnapshot = false;
    QString m_nearestExistingParent = "/";
    QString m_filterText;
    QString m_sortBy = "name";
    bool m_sortDescending = false;
    int m_selectedEntryIndex = -1;

    bool m_previewOpen = false;
    QString m_previewKind = "none";
    QString m_previewText;
    QString m_previewImageUrl;
    bool m_previewTruncated = false;
    QVariantMap m_previewMeta;

    bool m_historyOpen = false;
    bool m_historyLoading = false;
    QString m_historyTargetPath;
    QVariantList m_fileHistory;
    QFutureWatcher<QVariantList> m_historyWatcher;

    bool m_searchLoading = false;
    QVariantList m_searchResults;
    QString m_searchError;

    bool m_diffLoading = false;
    int m_compareSnapshotIndex = -1;
    QVariantList m_diffEntries;
    QString m_diffSummary;
    QString m_fileDiffPath;
    QString m_fileDiffText;

    bool m_restoreBusy = false;
    int m_restoreProgress = 0;
    QString m_restoreStatus;
    QString m_restoreLog;
    std::shared_ptr<std::atomic_bool> m_restoreCancel;
    std::unique_ptr<QEventLoopLocker> m_restoreLocker;

    bool m_remoteDryRunLoading = false;
    QString m_remoteDryRunOutput;
    QString m_remoteSshTarget;
    QString m_remoteDestPath;
    bool m_remoteUseSudo = false;
    QString m_remoteBackupSuffix;
    QString m_remoteSourcePhysicalPath;
    bool m_remoteSourceIsDir = false;

    int m_keepDaily = 30;
    int m_keepWeekly = 12;
    int m_keepMonthly = 24;
    int m_keepYearly = 10;
    bool m_cleanupPrune = false;
    bool m_cleanupLowImpact = true;
    bool m_cleanupDryRunLoading = false;
    bool m_cleanupDryRunReady = false;
    bool m_cleanupBusy = false;
    bool m_cleanupRepoLocked = false;
    bool m_pendingForgetAfterUnlock = false;
    int m_cleanupProgress = -1;
    QString m_cleanupStageLabel;
    QString m_cleanupStageText;
    int m_cleanupKeepCount = 0;
    int m_cleanupRemoveCount = 0;
    QVariantList m_cleanupItems;
    QString m_cleanupLog;
    QString m_cleanupError;
    std::unique_ptr<QEventLoopLocker> m_cleanupLocker;
};
