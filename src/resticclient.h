#pragma once

#include "repoconfig.h"

#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

struct SnapshotInfo {
    QString id;
    QString shortId;
    QString timeIso;
    QString displayDate;
    QString hostname;
    QString username;
    QStringList paths;
    QStringList tags;

    QVariantMap toVariantMap() const;
};

class ResticClient : public QObject {
    Q_OBJECT

public:
    explicit ResticClient(QObject *parent = nullptr);
    ~ResticClient() override;

    void setBinaries(const QString &resticBin,
                     const QString &fusermountBin,
                     const QString &rsyncBin,
                     const QString &diffBin);

    // Deterministic override for tests and --demo mode (skips FUSE mount).
    void setMountedRootOverride(const QString &path);
    QString mountedRoot() const;
    bool isMounted() const;

    struct CommandSpec {
        QString program;
        QStringList args;
    };

    struct CleanupProgressInfo {
        bool hasProgress = false;
        int percent = -1;
        QString detail;
        QString stageKey;
    };

    QProcessEnvironment buildEnv(const RepoEntry &repo, const QString &sessionPassword) const;
    QProcessEnvironment buildCleanupEnv(const RepoEntry &repo, const QString &sessionPassword, bool lowImpact) const;

    static CommandSpec wrapLowImpact(const QString &program,
                                     const QStringList &args,
                                     bool lowImpact,
                                     const QString &ioniceBin = QString(),
                                     const QString &niceBin = QString());
    static CleanupProgressInfo parseCleanupLine(const QString &line);

    static QStringList buildRsyncArgs(const QString &localSourcePath,
                                      bool sourceIsDir,
                                      const QString &sshTarget,
                                      const QString &remoteDestPath,
                                      const QString &backupSuffix,
                                      bool useSudo,
                                      bool dryRun);

    static QStringList buildForgetArgs(int keepDaily,
                                       int keepWeekly,
                                       int keepMonthly,
                                       int keepYearly,
                                       bool prune,
                                       bool dryRun);

    // Async operations
    void mountRepo(const RepoEntry &repo, const QString &sessionPassword);
    void unmountRepo();

    void fetchSnapshots(const RepoEntry &repo, const QString &sessionPassword);
    void searchFiles(const RepoEntry &repo,
                     const QString &sessionPassword,
                     const QString &query,
                     const QString &snapshotId);
    void cancelSearch();

    void diffSnapshots(const RepoEntry &repo,
                       const QString &sessionPassword,
                       const QString &snapA,
                       const QString &snapB);

    void runTextDiff(const QString &pathA, const QString &pathB);

    void runRemoteRestore(const QString &localSourcePath,
                          bool sourceIsDir,
                          const QString &sshTarget,
                          const QString &remoteDestPath,
                          const QString &backupSuffix,
                          bool useSudo,
                          bool dryRun);
    void cancelRemoteRestore();

    void runForgetDryRun(const RepoEntry &repo,
                         const QString &sessionPassword,
                         int keepDaily,
                         int keepWeekly,
                         int keepMonthly,
                         int keepYearly);
    void runForgetExecute(const RepoEntry &repo,
                          const QString &sessionPassword,
                          int keepDaily,
                          int keepWeekly,
                          int keepMonthly,
                          int keepYearly,
                          bool prune,
                          bool lowImpact = true);
    void runUnlock(const RepoEntry &repo, const QString &sessionPassword);
    void cancelCleanup();

signals:
    void mountReady(const QString &mountRoot);
    void mountFailed(int exitCode, const QString &error, bool authFailed);
    void unmounted();

    void snapshotsLoaded(const QList<SnapshotInfo> &snapshots);
    void snapshotsFailed(int exitCode, const QString &error, bool authFailed);

    void searchFinished(const QVariantList &results);
    void searchFailed(const QString &error);

    void diffFinished(const QVariantList &entries, const QString &summary);
    void diffFailed(const QString &error);

    void textDiffFinished(const QString &diffText);

    void remoteRestoreOutput(const QString &line);
    void remoteRestoreFinished(bool dryRun, bool success, const QString &error);

    void forgetDryRunFinished(const QVariantList &items, int keepCount, int removeCount, const QString &error);
    void cleanupOutput(const QString &line);
    void cleanupProgress(int percent, const QString &detail, const QString &stageKey);
    void cleanupFinished(bool success, int exitCode, const QString &error);
    void unlockFinished(bool success, const QString &error);

private:
    void cleanupMountPoint();

    QString m_resticBin = "restic";
    QString m_fusermountBin = "fusermount3";
    QString m_rsyncBin = "rsync";
    QString m_diffBin = "diff";

    QString m_mountedRootOverride;
    QString m_mountPoint;
    bool m_mounted = false;
    bool m_unmounting = false;
    int m_mountSeq = 0;

    QProcess *m_mountProcess = nullptr;
    QTimer m_mountWaitTimer;
    int m_mountWaitTicks = 0;

    QProcess *m_snapshotsProcess = nullptr;
    QProcess *m_searchProcess = nullptr;
    QProcess *m_diffProcess = nullptr;
    QProcess *m_textDiffProcess = nullptr;
    QProcess *m_rsyncProcess = nullptr;
    QProcess *m_forgetDryRunProcess = nullptr;
    QProcess *m_cleanupProcess = nullptr;
    QByteArray m_cleanupReadBuf;
};
