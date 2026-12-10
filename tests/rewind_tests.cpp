#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "filepicker.h"
#include "iconprovider.h"
#include "repoconfig.h"
#include "resticclient.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

class FakeFilePicker : public FilePicker {
public:
    explicit FakeFilePicker(const QString &dirToReturn, QObject *parent = nullptr)
        : FilePicker(parent), m_dir(dirToReturn) {}

    void pickDirectory(const QString &,
                       const QString &,
                       std::function<void(const QString &)> callback) override {
        if (callback)
            callback(m_dir);
    }

private:
    QString m_dir;
};

QList<SnapshotInfo> makeSampleSnapshots() {
    SnapshotInfo s1;
    s1.id = "aaaa1111000000000000000000000000";
    s1.shortId = "aaaa1111";
    s1.timeIso = "2026-12-07T12:00:00-07:00";
    s1.displayDate = "2026-12-07 12:00:00";
    s1.hostname = "web-01";

    SnapshotInfo s2;
    s2.id = "bbbb2222000000000000000000000000";
    s2.shortId = "bbbb2222";
    s2.timeIso = "2026-12-06T12:00:00-07:00";
    s2.displayDate = "2026-12-06 12:00:00";
    s2.hostname = "web-01";

    return {s1, s2};
}

} // namespace

class RewindTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void repoConfigSavesLoadsAndAutoDiscovers() {
        QTemporaryDir dir;
        const QString cfgPath = dir.filePath("repos.json");
        const QString backupRoot = dir.filePath("Backup");

        QVERIFY(write(backupRoot + "/www/r.example/config", "{}"));
        QVERIFY(QDir().mkpath(backupRoot + "/www/r.example/snapshots"));
        QVERIFY(write(backupRoot + "/nube/config", "{}"));
        QVERIFY(QDir().mkpath(backupRoot + "/nube/snapshots"));
        QVERIFY(QDir().mkpath(backupRoot + "/not_a_repo"));

        RepoEntry configured;
        configured.id = "example";
        configured.name = "Example";
        configured.repoPath = backupRoot + "/www/r.example";
        configured.sshTarget = "admin@example.com";
        configured.useSudo = true;
        configured.keepDaily = 45;
        configured.keepWeekly = 16;
        configured.keepMonthly = 36;
        configured.keepYearly = 12;
        QVERIFY(RepoConfig::saveRepos(cfgPath, {configured}));

        const QList<RepoEntry> loaded = RepoConfig::loadRepos(cfgPath, backupRoot);
        QCOMPARE(loaded.size(), 2);
        QCOMPARE(loaded[0].name, QString("Example"));
        QCOMPARE(loaded[0].sshTarget, QString("admin@example.com"));
        QCOMPARE(loaded[0].keepDaily, 45);
        QCOMPARE(loaded[0].keepWeekly, 16);
        QCOMPARE(loaded[0].keepMonthly, 36);
        QCOMPARE(loaded[0].keepYearly, 12);
        QVERIFY(!loaded[0].autoDiscovered);
        QVERIFY(loaded[0].available);

        QCOMPARE(loaded[1].id, QString("nube"));
        QVERIFY(loaded[1].autoDiscovered);
        QVERIFY(loaded[1].available);

        // Backend immediately prompts for password when repo has no passwordFile
        Backend backend(cfgPath, backupRoot);
        QVERIFY(backend.needsPassword());

        // Unmounted configured local repo is marked unavailable
        RepoEntry missingRepo;
        missingRepo.id = "archive";
        missingRepo.name = "Archive";
        missingRepo.repoPath = dir.filePath("MissingDisk/archive");
        QVERIFY(RepoConfig::saveRepos(cfgPath, {configured, missingRepo}));

        const QList<RepoEntry> reloaded = RepoConfig::loadRepos(cfgPath, dir.filePath("MissingDisk"));
        QCOMPARE(reloaded.size(), 2);
        QVERIFY(reloaded[0].available);
        QVERIFY(!reloaded[1].available);
    }

    void rsyncArgsEnforceSafetyInvariant() {
        const QStringList dry = ResticClient::buildRsyncArgs(
            "/tmp/mount/ids/aaaa1111/etc/nginx",
            true,
            "admin@host",
            "/etc/nginx",
            ".bak.20261208",
            true,
            true);

        QVERIFY(dry.contains("--dry-run"));
        QVERIFY(dry.contains("--backup"));
        QVERIFY(dry.contains("--suffix=.bak.20261208"));
        QVERIFY(dry.contains("--rsync-path=sudo rsync"));
        for (const QString &arg : dry)
            QVERIFY2(!arg.contains("--delete"), qPrintable("Forbidden delete flag: " + arg));

        const QStringList live = ResticClient::buildRsyncArgs(
            "/tmp/mount/ids/aaaa1111/etc/nginx/nginx.conf",
            false,
            "admin@host",
            "/etc/nginx/nginx.conf",
            ".bak.20261208",
            false,
            false);
        QVERIFY(!live.contains("--dry-run"));
        QVERIFY(live.contains("--backup"));
        QVERIFY(!live.contains("--rsync-path=sudo rsync"));
    }

    void browserTimeMachineSyncAndMissingBanner() {
        QTemporaryDir dir;
        const QString mountRoot = dir.filePath("mount");
        QVERIFY(write(mountRoot + "/ids/aaaa1111/etc/nginx/nginx.conf", "listen 443;\n"));
        QVERIFY(write(mountRoot + "/ids/aaaa1111/etc/nginx/extra.conf", "gzip on;\n"));
        QVERIFY(write(mountRoot + "/ids/aaaa1111/var/log/app.bin", QByteArray("ELF\0\1\2", 6)));
        QVERIFY(write(mountRoot + "/ids/bbbb2222/etc/hosts", "127.0.0.1 localhost\n"));

        RepoEntry repo;
        repo.id = "www";
        repo.name = "Web";
        repo.repoPath = dir.filePath("repo");
        repo.available = true;

        Backend backend(dir.filePath("repos.json"), dir.filePath("Backup"));
        backend.setDemoState(mountRoot, {repo}, makeSampleSnapshots());

        backend.navigateTo("/etc/nginx");
        QCOMPARE(backend.currentPath(), QString("/etc/nginx"));
        QVERIFY(!backend.pathMissingInSnapshot());
        QCOMPARE(backend.entries().size(), 2);

        // Quick preview on text file
        backend.setSelectedEntryIndex(1); // nginx.conf (alphabetical: extra.conf, nginx.conf)
        backend.togglePreview();
        QVERIFY(backend.previewOpen());
        QCOMPARE(backend.previewKind(), QString("text"));
        QVERIFY(backend.previewText().contains("listen 443;"));

        // Step to older snapshot where /etc/nginx did not exist
        backend.stepOlderSnapshot();
        QCOMPARE(backend.currentSnapshotShortId(), QString("bbbb2222"));
        QCOMPARE(backend.currentPath(), QString("/etc/nginx"));
        QVERIFY(backend.pathMissingInSnapshot());
        QCOMPARE(backend.nearestExistingParent(), QString("/etc"));

        backend.jumpToNearestParent();
        QCOMPARE(backend.currentPath(), QString("/etc"));
        QVERIFY(!backend.pathMissingInSnapshot());
        QCOMPARE(backend.entries().size(), 1);
    }

    void toggleSortSwitchesFieldAndDirection() {
        QTemporaryDir dir;
        const QString mountRoot = dir.filePath("mount");
        QVERIFY(write(mountRoot + "/ids/aaaa1111/etc/a.txt", "1"));
        QVERIFY(write(mountRoot + "/ids/aaaa1111/etc/b.txt", "123456"));

        RepoEntry repo;
        repo.id = "www";
        repo.name = "Web";
        repo.repoPath = dir.filePath("repo");
        repo.available = true;

        Backend backend(dir.filePath("repos.json"), dir.filePath("Backup"));
        backend.setDemoState(mountRoot, {repo}, makeSampleSnapshots());
        backend.navigateTo("/etc");

        QCOMPARE(backend.sortBy(), QString("name"));
        QVERIFY(!backend.sortDescending());
        QCOMPARE(backend.entries()[0].toMap().value("name").toString(), QString("a.txt"));

        backend.toggleSort("name");
        QVERIFY(backend.sortDescending());
        QCOMPARE(backend.entries()[0].toMap().value("name").toString(), QString("b.txt"));

        backend.toggleSort("size");
        QCOMPARE(backend.sortBy(), QString("size"));
        QVERIFY(!backend.sortDescending());
        QCOMPARE(backend.entries()[0].toMap().value("name").toString(), QString("a.txt"));

        backend.toggleSort("size");
        QVERIFY(backend.sortDescending());
        QCOMPARE(backend.entries()[0].toMap().value("name").toString(), QString("b.txt"));
    }

    void unmountRepoCleansUpRunningProcessWithoutCrash() {
        QTemporaryDir dir;
        const QString fakeRestic = dir.filePath("restic");
        QVERIFY(write(fakeRestic,
                      "#!/bin/bash\n"
                      "sleep 10 &\n"
                      "wait\n"));
        QFile::setPermissions(fakeRestic, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        RepoEntry repo;
        repo.id = "www";
        repo.name = "Web";
        repo.repoPath = dir.filePath("repo");
        repo.available = true;

        ResticClient client;
        client.setBinaries(fakeRestic, "", "", "");
        client.mountRepo(repo, "secret");
        QTest::qWait(80);
        client.unmountRepo();
        QVERIFY(!client.isMounted());
    }

    void fileHistoryAndLocalRestoreWork() {
        QTemporaryDir dir;
        const QString mountRoot = dir.filePath("mount");
        const QString restoreDest = dir.filePath("restored");
        QVERIFY(QDir().mkpath(restoreDest));

        QVERIFY(write(mountRoot + "/ids/aaaa1111/etc/app.conf", "version=2\nlonger\n"));
        QVERIFY(write(mountRoot + "/ids/bbbb2222/etc/app.conf", "version=1\n"));

        RepoEntry repo;
        repo.id = "www";
        repo.name = "Web";
        repo.repoPath = dir.filePath("repo");
        repo.available = true;

        auto *picker = new FakeFilePicker(restoreDest);
        Backend backend(dir.filePath("repos.json"), dir.filePath("Backup"), picker);
        backend.setDemoState(mountRoot, {repo}, makeSampleSnapshots());
        backend.navigateTo("/etc");

        // File history
        QSignalSpy historySpy(&backend, &Backend::historyChanged);
        backend.loadFileHistory("/etc/app.conf");
        QTRY_VERIFY(!backend.historyLoading());
        QCOMPARE(backend.fileHistory().size(), 2);
        QVERIFY(backend.fileHistory()[0].toMap().value("changed").toBool());

        // Local restore via fake FilePicker
        backend.setSelectedEntryIndex(0);
        backend.restoreSelectedLocally();
        QTRY_VERIFY(!backend.restoreBusy());
        QCOMPARE(backend.restoreProgress(), 100);
        QVERIFY(QFileInfo::exists(restoreDest + "/app.conf"));
    }

    void globalSearchAndSnapshotDiffParseFakeRestic() {
        QTemporaryDir dir;
        const QString mountRoot = dir.filePath("mount");
        QVERIFY(write(mountRoot + "/ids/aaaa1111/etc/app.conf", "line1\nline2-new\n"));
        QVERIFY(write(mountRoot + "/ids/bbbb2222/etc/app.conf", "line1\nline2-old\n"));

        const QString fakeRestic = dir.filePath("restic");
        QVERIFY(write(fakeRestic,
                      "#!/bin/bash\n"
                      "if [ \"$1\" = \"find\" ]; then\n"
                      "  echo '[{\"hits\":1,\"snapshot\":\"aaaa111100000000\",\"matches\":[{\"path\":\"/etc/app.conf\",\"type\":\"file\",\"size\":16}]}]'\n"
                      "  exit 0\n"
                      "fi\n"
                      "if [ \"$1\" = \"diff\" ]; then\n"
                      "  echo '{\"message_type\":\"change\",\"path\":\"/etc/app.conf\",\"modifier\":\"M\"}'\n"
                      "  echo '{\"message_type\":\"statistics\",\"added\":{\"files\":0},\"removed\":{\"files\":0},\"changed_files\":1}'\n"
                      "  exit 0\n"
                      "fi\n"
                      "exit 1\n"));
        QFile::setPermissions(fakeRestic, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        RepoEntry repo;
        repo.id = "www";
        repo.name = "Web";
        repo.repoPath = dir.filePath("repo");
        repo.available = true;

        Backend backend(dir.filePath("repos.json"), dir.filePath("Backup"));
        backend.resticClient()->setBinaries(fakeRestic, "", "", "");
        backend.setDemoState(mountRoot, {repo}, makeSampleSnapshots());

        backend.runGlobalSearch("app.conf", true);
        QTRY_VERIFY(!backend.searchLoading());
        QCOMPARE(backend.searchResults().size(), 1);
        QCOMPARE(backend.searchResults()[0].toMap().value("path").toString(), QString("/etc/app.conf"));

        backend.compareWithSnapshot(1);
        QTRY_VERIFY(!backend.diffLoading());
        QCOMPARE(backend.diffEntries().size(), 1);
        QCOMPARE(backend.diffEntries()[0].toMap().value("modifier").toString(), QString("M"));

        backend.inspectDiffEntry("/etc/app.conf");
        QTRY_VERIFY(backend.fileDiffText().contains("-line2-old"));
        QVERIFY(backend.fileDiffText().contains("+line2-new"));
    }

    void forgetArgsEnforceSafetyInvariant() {
        const QStringList dry = ResticClient::buildForgetArgs(30, 12, 24, 10, true, true);
        QVERIFY(dry.contains("forget"));
        QVERIFY(dry.contains("--no-lock"));
        QVERIFY(dry.contains("--dry-run"));
        QVERIFY(dry.contains("--json"));
        QVERIFY(dry.contains("--keep-daily"));
        QVERIFY(dry.contains("30"));
        QVERIFY(dry.contains("--keep-weekly"));
        QVERIFY(dry.contains("12"));
        QVERIFY(dry.contains("--keep-monthly"));
        QVERIFY(dry.contains("24"));
        QVERIFY(dry.contains("--keep-yearly"));
        QVERIFY(dry.contains("10"));
        QVERIFY(!dry.contains("--prune"));
        QVERIFY(!dry.contains("--unsafe-allow-remove-all"));

        const QStringList livePrune = ResticClient::buildForgetArgs(14, 8, 12, 5, true, false);
        QVERIFY(!livePrune.contains("--dry-run"));
        QVERIFY(livePrune.contains("--prune"));
        QVERIFY(!livePrune.contains("--unsafe-allow-remove-all"));
    }

    void cleanupDryRunParsesFakeResticAndPresets() {
        QTemporaryDir dir;
        const QString mountRoot = dir.filePath("mount");
        QVERIFY(write(mountRoot + "/ids/aaaa1111/etc/app.conf", "v1\n"));

        const QString fakeRestic = dir.filePath("restic");
        QVERIFY(write(fakeRestic,
                      "#!/bin/bash\n"
                      "if [ \"$1\" = \"forget\" ]; then\n"
                      "  echo '[{\"keep\":[{\"id\":\"aaaa111100000000\",\"short_id\":\"aaaa1111\",\"time\":\"2026-12-07T12:00:00Z\",\"hostname\":\"web-01\"}],\"remove\":[{\"id\":\"bbbb222200000000\",\"short_id\":\"bbbb2222\",\"time\":\"2026-12-06T12:00:00Z\",\"hostname\":\"web-01\"}],\"reasons\":[{\"snapshot\":{\"short_id\":\"aaaa1111\"},\"matches\":[\"daily\",\"yearly\"]}]}]'\n"
                      "  exit 0\n"
                      "fi\n"
                      "exit 1\n"));
        QFile::setPermissions(fakeRestic, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        RepoEntry repo;
        repo.id = "www";
        repo.name = "Web";
        repo.repoPath = dir.filePath("repo");
        repo.available = true;

        Backend backend(dir.filePath("repos.json"), dir.filePath("Backup"));
        backend.resticClient()->setBinaries(fakeRestic, "", "", "");
        backend.setDemoState(mountRoot, {repo}, makeSampleSnapshots(), false);

        backend.applyCleanupPreset("balanced");
        QCOMPARE(backend.keepDaily(), 14);
        QCOMPARE(backend.keepWeekly(), 8);
        QCOMPARE(backend.keepMonthly(), 12);
        QCOMPARE(backend.keepYearly(), 5);
        QTRY_VERIFY(!backend.cleanupDryRunLoading());
        QVERIFY(backend.cleanupDryRunReady());
        QCOMPARE(backend.cleanupKeepCount(), 1);
        QCOMPARE(backend.cleanupRemoveCount(), 1);
        QCOMPARE(backend.cleanupItems().size(), 2);
        QCOMPARE(backend.cleanupItems()[0].toMap().value("action").toString(), QString("keep"));
        QCOMPARE(backend.cleanupItems()[0].toMap().value("reasons").toString(), QString("daily, yearly"));
        QCOMPARE(backend.cleanupItems()[1].toMap().value("action").toString(), QString("remove"));

        backend.applyCleanupPreset("ultra");
        QCOMPARE(backend.keepDaily(), 60);
        QCOMPARE(backend.keepWeekly(), 52);
        QCOMPARE(backend.keepMonthly(), 60);
        QCOMPARE(backend.keepYearly(), 10);

        backend.applyCleanupPreset("institutional");
        QCOMPARE(backend.keepDaily(), 30);
        QCOMPARE(backend.keepWeekly(), 12);
        QCOMPARE(backend.keepMonthly(), 24);
        QCOMPARE(backend.keepYearly(), 10);

        // Zero rules should be rejected cleanly
        backend.setKeepDaily(0);
        backend.setKeepWeekly(0);
        backend.setKeepMonthly(0);
        backend.setKeepYearly(0);
        backend.runCleanupDryRun();
        QVERIFY(!backend.cleanupDryRunReady());
        QVERIFY(!backend.cleanupError().isEmpty());
    }

    void cleanupLockedSetsFlagAndUnlockClearsIt() {
        QTemporaryDir dir;
        const QString mountRoot = dir.filePath("mount");
        QVERIFY(write(mountRoot + "/ids/aaaa1111/etc/app.conf", "v1\n"));

        const QString callsFile = dir.filePath("restic_calls");
        const QString fakeRestic = dir.filePath("restic");
        QVERIFY(write(fakeRestic,
                      "#!/bin/bash\n"
                      "echo \"$@\" >> '" + callsFile.toUtf8() + "'\n"
                      "if [ \"$1\" = \"forget\" ]; then\n"
                      "  for a in \"$@\"; do\n"
                      "    if [ \"$a\" = \"--dry-run\" ]; then\n"
                      "      echo '[{\"keep\":[{\"id\":\"aaaa111100000000\",\"short_id\":\"aaaa1111\",\"time\":\"2026-12-07T12:00:00Z\",\"hostname\":\"web-01\"}],\"remove\":[{\"id\":\"bbbb222200000000\",\"short_id\":\"bbbb2222\",\"time\":\"2026-12-06T12:00:00Z\",\"hostname\":\"web-01\"}],\"reasons\":[]}]'\n"
                      "      exit 0\n"
                      "    fi\n"
                      "  done\n"
                      "  echo 'repository is already locked by PID 123' >&2\n"
                      "  exit 11\n"
                      "fi\n"
                      "if [ \"$1\" = \"unlock\" ]; then\n"
                      "  echo 'successfully removed 1 locks'\n"
                      "  exit 0\n"
                      "fi\n"
                      "exit 1\n"));
        QFile::setPermissions(fakeRestic, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        RepoEntry repo;
        repo.id = "www";
        repo.name = "Web";
        repo.repoPath = dir.filePath("repo");
        repo.available = true;
        QVERIFY(QDir().mkpath(repo.repoPath));
        QVERIFY(RepoConfig::saveRepos(dir.filePath("repos.json"), {repo}));

        Backend backend(dir.filePath("repos.json"), dir.filePath("Backup"));
        backend.resticClient()->setBinaries(fakeRestic, "", "", "");
        backend.setDemoState(mountRoot, {repo}, makeSampleSnapshots(), false);

        backend.runCleanupDryRun();
        QTRY_VERIFY(backend.cleanupDryRunReady());
        QCOMPARE(backend.cleanupRemoveCount(), 1);

        // executeCleanup() automatically runs `unlock -v` before `forget`
        backend.executeCleanup();
        QTRY_VERIFY(!backend.cleanupBusy());
        QVERIFY2(backend.cleanupRepoLocked(), qPrintable(backend.cleanupError() + " | " + backend.cleanupLog()));
        QVERIFY(backend.cleanupDryRunReady());

        backend.unlockStaleLocks();
        QTRY_VERIFY(!backend.cleanupBusy());
        QVERIFY(!backend.cleanupRepoLocked());
        QVERIFY(backend.cleanupError().isEmpty());

        QFile f(callsFile);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QStringList calls = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(calls.size(), 4);
        QVERIFY(calls[0].startsWith("forget --no-lock --dry-run"));
        QCOMPARE(calls[1], QString("unlock -v"));
        QVERIFY(calls[2].startsWith("forget --keep-daily"));
        QCOMPARE(calls[3], QString("unlock -v"));
    }

    void iconProviderRendersTintedSvg() {
        IconProvider provider;
        QSize sz;
        const QImage whiteIcon = provider.requestImage("refresh/ffffff", &sz, QSize(30, 30));
        QVERIFY(!whiteIcon.isNull());
        QCOMPARE(whiteIcon.size(), QSize(30, 30));

        const QImage blackIcon = provider.requestImage("download/000000", &sz, QSize(24, 24));
        QVERIFY(!blackIcon.isNull());
        QCOMPARE(blackIcon.size(), QSize(24, 24));
    }

    void lowImpactWrappingAndEnvWork() {
        const auto wrapped = ResticClient::wrapLowImpact(
            "/usr/bin/restic", {"forget", "--prune"}, true, "/usr/bin/ionice", "/usr/bin/nice");
        QCOMPARE(wrapped.program, QString("/usr/bin/ionice"));
        QCOMPARE(wrapped.args,
                 (QStringList{"-c", "3", "/usr/bin/nice", "-n", "19", "/usr/bin/restic", "forget", "--prune"}));

        const auto plain = ResticClient::wrapLowImpact(
            "/usr/bin/restic", {"forget"}, false, "/usr/bin/ionice", "/usr/bin/nice");
        QCOMPARE(plain.program, QString("/usr/bin/restic"));
        QCOMPARE(plain.args, QStringList{"forget"});

        RepoEntry repo;
        repo.repoPath = "/tmp/repo";
        ResticClient client;
        const QProcessEnvironment lowEnv = client.buildCleanupEnv(repo, "pw", true);
        QCOMPARE(lowEnv.value("RESTIC_PROGRESS_FPS"), QString("1"));
        QCOMPARE(lowEnv.value("GOMAXPROCS"), QString("1"));
        QCOMPARE(lowEnv.value("GOMEMLIMIT"), QString("512MiB"));
        QCOMPARE(lowEnv.value("GOGC"), QString("25"));

        const QProcessEnvironment normalEnv = client.buildCleanupEnv(repo, "pw", false);
        QCOMPARE(normalEnv.value("RESTIC_PROGRESS_FPS"), QString("1"));
        QVERIFY(!normalEnv.contains("GOMAXPROCS"));
        QVERIFY(!normalEnv.contains("GOMEMLIMIT"));
        QVERIFY(!normalEnv.contains("GOGC"));
    }

    void parseCleanupProgressExtractsStagesAndPercent() {
        const auto stage = ResticClient::parseCleanupLine("repacking packs");
        QVERIFY(!stage.hasProgress);
        QCOMPARE(stage.stageKey, QString("repacking"));

        const auto prog = ResticClient::parseCleanupLine("[1:23] 42.50%  123 / 289 packs repacked");
        QVERIFY(prog.hasProgress);
        QCOMPARE(prog.percent, 43);
        QCOMPARE(prog.detail, QString("123 / 289 packs repacked"));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void englishCatalogListsEveryString() {
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        QTemporaryDir dir;
        const QString mountRoot = dir.filePath("mount");
        QVERIFY(write(mountRoot + "/ids/aaaa1111/etc/nginx/nginx.conf", "server {}\n"));
        QVERIFY(write(mountRoot + "/ids/bbbb2222/etc/nginx/nginx.conf", "server { listen 80; }\n"));

        RepoEntry repo;
        repo.id = "www";
        repo.name = "Web";
        repo.repoPath = dir.filePath("repo");
        repo.available = true;

        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.filePath("repos.json"), dir.filePath("Backup"));
        backend.setDemoState(mountRoot, {repo}, makeSampleSnapshots());
        backend.navigateTo("/etc/nginx");

        QQmlApplicationEngine engine;
        engine.addImageProvider("icon", new IconProvider);
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Space toggles Quick Preview
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_VERIFY(backend.previewOpen());

        // [ and ] travel in time
        QTest::keyClick(window, '[');
        QCOMPARE(backend.currentSnapshotShortId(), QString("bbbb2222"));
        QTest::keyClick(window, ']');
        QCOMPARE(backend.currentSnapshotShortId(), QString("aaaa1111"));

        // ? opens and Escape closes shortcuts overlay
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(RewindTests)
#include "rewind_tests.moc"
