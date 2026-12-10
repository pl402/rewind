#include "repoconfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

QVariantMap RepoEntry::toVariantMap() const {
    return {
        {"id", id},
        {"name", name},
        {"repoPath", repoPath},
        {"passwordFile", passwordFile},
        {"passwordCommand", passwordCommand},
        {"sshTarget", sshTarget},
        {"remoteBasePath", remoteBasePath},
        {"useSudo", useSudo},
        {"autoDiscovered", autoDiscovered},
        {"available", available},
        {"keepDaily", keepDaily},
        {"keepWeekly", keepWeekly},
        {"keepMonthly", keepMonthly},
        {"keepYearly", keepYearly},
    };
}

RepoEntry RepoEntry::fromVariantMap(const QVariantMap &map) {
    RepoEntry e;
    e.id = map.value("id").toString();
    e.name = map.value("name").toString();
    e.repoPath = RepoConfig::normalizeRepoPath(map.value("repoPath").toString());
    e.passwordFile = map.value("passwordFile").toString();
    e.passwordCommand = map.value("passwordCommand").toString();
    e.sshTarget = map.value("sshTarget").toString();
    e.remoteBasePath = map.value("remoteBasePath").toString();
    e.useSudo = map.value("useSudo").toBool();
    e.autoDiscovered = map.value("autoDiscovered").toBool();
    e.available = map.value("available").toBool();
    e.keepDaily = qMax(0, map.value("keepDaily", 30).toInt());
    e.keepWeekly = qMax(0, map.value("keepWeekly", 12).toInt());
    e.keepMonthly = qMax(0, map.value("keepMonthly", 24).toInt());
    e.keepYearly = qMax(0, map.value("keepYearly", 10).toInt());
    if (e.id.isEmpty() && !e.repoPath.isEmpty())
        e.id = QFileInfo(e.repoPath).fileName();
    if (e.name.isEmpty())
        e.name = e.id.isEmpty() ? e.repoPath : e.id;
    return e;
}

namespace RepoConfig {

QString defaultConfigPath() {
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return cfg + "/rewind/repos.json";
}

QString defaultBackupRoot() {
    // Automounted media live under the session user, which varies per machine.
    QString user = QString::fromUtf8(qgetenv("USER"));
    if (user.isEmpty())
        user = QFileInfo(QDir::homePath()).fileName();
    return "/run/media/" + user + "/Backup";
}

bool isRemoteRepoPath(const QString &repoPath) {
    return repoPath.startsWith("sftp:")
        || repoPath.startsWith("rest:")
        || repoPath.startsWith("s3:")
        || repoPath.startsWith("b2:")
        || repoPath.startsWith("azure:")
        || repoPath.startsWith("gs:")
        || repoPath.startsWith("rclone:");
}

QString normalizeRepoPath(const QString &repoPath) {
    const QString trimmed = repoPath.trimmed();
    if (trimmed.isEmpty() || isRemoteRepoPath(trimmed))
        return trimmed;
    QString clean = QDir::cleanPath(trimmed);
    if (clean.size() > 1 && clean.endsWith('/'))
        clean.chop(1);
    return clean;
}

bool looksLikeResticRepo(const QString &dirPath) {
    QDir dir(dirPath);
    if (!dir.exists())
        return false;
    return QFileInfo::exists(dir.filePath("config")) && QDir(dir.filePath("snapshots")).exists();
}

QList<RepoEntry> loadRepos(const QString &configPath, const QString &backupRoot) {
    QList<RepoEntry> result;
    QSet<QString> seenPaths;

    QFile file(configPath);
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        QJsonArray arr;
        if (doc.isArray()) {
            arr = doc.array();
        } else if (doc.isObject()) {
            arr = doc.object().value("repos").toArray();
        }
        for (const QJsonValue &val : arr) {
            if (!val.isObject())
                continue;
            RepoEntry entry = RepoEntry::fromVariantMap(val.toObject().toVariantMap());
            if (entry.repoPath.isEmpty() || seenPaths.contains(entry.repoPath))
                continue;
            entry.autoDiscovered = false;
            entry.available = isRemoteRepoPath(entry.repoPath) || QDir(entry.repoPath).exists();
            seenPaths.insert(entry.repoPath);
            result.append(entry);
        }
    }

    // Auto-discover Restic repositories in backupRoot (depth 1 and depth 2, e.g. Backup/www/r.*)
    if (!backupRoot.isEmpty() && QDir(backupRoot).exists()) {
        auto tryDiscoverDir = [&](const QFileInfo &child) {
            const QString norm = normalizeRepoPath(child.absoluteFilePath());
            if (seenPaths.contains(norm) || !looksLikeResticRepo(norm))
                return false;
            RepoEntry disc;
            disc.id = child.fileName();
            disc.name = child.fileName();
            disc.repoPath = norm;
            disc.autoDiscovered = true;
            disc.available = true;
            seenPaths.insert(norm);
            result.append(disc);
            return true;
        };

        const QFileInfoList children = QDir(backupRoot).entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name);
        for (const QFileInfo &child : children) {
            if (!tryDiscoverDir(child)) {
                const QFileInfoList grandChildren = QDir(child.absoluteFilePath()).entryInfoList(
                    QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name);
                for (const QFileInfo &grand : grandChildren)
                    tryDiscoverDir(grand);
            }
        }
    }

    return result;
}

bool saveRepos(const QString &configPath, const QList<RepoEntry> &repos) {
    const QFileInfo info(configPath);
    if (!QDir().mkpath(info.absolutePath()))
        return false;

    QJsonArray arr;
    for (const RepoEntry &entry : repos) {
        if (entry.repoPath.isEmpty())
            continue;
        QJsonObject obj;
        obj.insert("id", entry.id);
        obj.insert("name", entry.name);
        obj.insert("repoPath", normalizeRepoPath(entry.repoPath));
        if (!entry.passwordFile.isEmpty())
            obj.insert("passwordFile", entry.passwordFile);
        if (!entry.passwordCommand.isEmpty())
            obj.insert("passwordCommand", entry.passwordCommand);
        if (!entry.sshTarget.isEmpty())
            obj.insert("sshTarget", entry.sshTarget);
        if (!entry.remoteBasePath.isEmpty())
            obj.insert("remoteBasePath", entry.remoteBasePath);
        if (entry.useSudo)
            obj.insert("useSudo", true);
        obj.insert("keepDaily", entry.keepDaily);
        obj.insert("keepWeekly", entry.keepWeekly);
        obj.insert("keepMonthly", entry.keepMonthly);
        obj.insert("keepYearly", entry.keepYearly);
        arr.append(obj);
    }

    QSaveFile out(configPath);
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    const QByteArray payload = QJsonDocument(arr).toJson(QJsonDocument::Indented);
    if (out.write(payload) != payload.size()) {
        out.cancelWriting();
        return false;
    }
    return out.commit();
}

} // namespace RepoConfig
