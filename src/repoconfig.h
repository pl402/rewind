#pragma once

#include <QList>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

struct RepoEntry {
    QString id;
    QString name;
    QString repoPath;
    QString passwordFile;
    QString passwordCommand;
    QString sshTarget;
    QString remoteBasePath;
    bool useSudo = false;
    bool autoDiscovered = false;
    bool available = false;
    int keepDaily = 30;
    int keepWeekly = 12;
    int keepMonthly = 24;
    int keepYearly = 10;

    QVariantMap toVariantMap() const;
    static RepoEntry fromVariantMap(const QVariantMap &map);
};

namespace RepoConfig {

QString defaultConfigPath();
QString defaultBackupRoot();

bool isRemoteRepoPath(const QString &repoPath);
QString normalizeRepoPath(const QString &repoPath);
bool looksLikeResticRepo(const QString &dirPath);

QList<RepoEntry> loadRepos(const QString &configPath, const QString &backupRoot);
bool saveRepos(const QString &configPath, const QList<RepoEntry> &repos);

} // namespace RepoConfig
