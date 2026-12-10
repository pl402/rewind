// rewind — Time Machine snapshot explorer for Restic backups.

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "iconprovider.h"
#include "theme.h"
#include "translator.h"

namespace {

void writeTextFile(const QString &path, const QByteArray &content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(content);
}

void writeDemoImage(const QString &path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QImage img(320, 180, QImage::Format_ARGB32);
    img.fill(QColor("#1c1917"));
    for (int y = 40; y < 140; ++y) {
        for (int x = 60; x < 260; ++x) {
            if ((x - 160) * (x - 160) + (y - 90) * (y - 90) < 2500)
                img.setPixelColor(x, y, QColor("#a14bff"));
        }
    }
    img.save(path, "PNG");
}

void setupDemoEnvironment(Backend &backend, QTemporaryDir &demoDir) {
    const QString mountRoot = demoDir.path() + "/mount";
    const QStringList ids = {"8d1d021f", "40586f4f", "7c9e210a", "1b3a9f44"};

    // Snapshot 1 (latest): 8d1d021f
    writeTextFile(mountRoot + "/ids/8d1d021f/etc/nginx/nginx.conf",
                  "server {\n"
                  "    listen 443 ssl http2;\n"
                  "    server_name portal.example.org;\n"
                  "    root /srv/www/public;\n"
                  "    ssl_protocols TLSv1.3;\n"
                  "}\n");
    writeTextFile(mountRoot + "/ids/8d1d021f/srv/www/public/index.html",
                  "<!doctype html>\n<html>\n<body>\n  <h1>Portal v2.4</h1>\n</body>\n</html>\n");
    writeTextFile(mountRoot + "/ids/8d1d021f/srv/www/backup.sql",
                  "-- PostgreSQL dump 16.2\nCREATE TABLE users (id serial PRIMARY KEY, name text);\n");
    writeDemoImage(mountRoot + "/ids/8d1d021f/srv/www/public/logo.png");
    writeTextFile(mountRoot + "/ids/8d1d021f/var/log/app.log",
                  "[2026-12-07 11:40:01] INFO Worker started\n"
                  "[2026-12-07 11:44:02] INFO Backup completed\n");

    // Snapshot 2: 40586f4f
    writeTextFile(mountRoot + "/ids/40586f4f/etc/nginx/nginx.conf",
                  "server {\n"
                  "    listen 443 ssl;\n"
                  "    server_name portal.example.org;\n"
                  "    root /srv/www/public;\n"
                  "}\n");
    writeTextFile(mountRoot + "/ids/40586f4f/srv/www/public/index.html",
                  "<!doctype html>\n<html>\n<body>\n  <h1>Portal v2.3</h1>\n</body>\n</html>\n");
    writeTextFile(mountRoot + "/ids/40586f4f/srv/www/backup.sql",
                  "-- PostgreSQL dump 16.2\nCREATE TABLE users (id serial PRIMARY KEY);\n");
    writeDemoImage(mountRoot + "/ids/40586f4f/srv/www/public/logo.png");

    // Snapshot 3: 7c9e210a (missing /srv/www/public)
    writeTextFile(mountRoot + "/ids/7c9e210a/etc/nginx/nginx.conf",
                  "server {\n    listen 80;\n    server_name portal.example.org;\n}\n");
    writeTextFile(mountRoot + "/ids/7c9e210a/srv/www/backup.sql",
                  "-- Initial dump\n");

    // Snapshot 4: 1b3a9f44
    writeTextFile(mountRoot + "/ids/1b3a9f44/etc/nginx/nginx.conf",
                  "server {\n    listen 80;\n}\n");

    QList<RepoEntry> repos;
    RepoEntry r1;
    r1.id = "www";
    r1.name = "Web Server (demo)";
    r1.repoPath = "/run/media/demo/Backup/www";
    r1.sshTarget = "admin@portal.example.org";
    r1.remoteBasePath = "";
    r1.useSudo = true;
    r1.available = true;
    repos << r1;

    RepoEntry r2;
    r2.id = "cloud";
    r2.name = "Cloud Storage (demo)";
    r2.repoPath = "/run/media/demo/Backup/cloud";
    r2.sshTarget = "ops@cloud.example.org";
    r2.remoteBasePath = "/srv/cloud";
    r2.available = true;
    repos << r2;

    QList<SnapshotInfo> snaps;
    const QStringList dates = {
        "2026-12-07 11:44:04",
        "2026-12-06 11:39:12",
        "2026-12-05 11:35:40",
        "2026-12-04 11:30:05",
    };
    const QStringList isos = {
        "2026-12-07T11:44:04-07:00",
        "2026-12-06T11:39:12-07:00",
        "2026-12-05T11:35:40-07:00",
        "2026-12-04T11:30:05-07:00",
    };
    for (int i = 0; i < ids.size(); ++i) {
        SnapshotInfo s;
        s.id = ids[i] + "0000000000000000000000000000";
        s.shortId = ids[i];
        s.timeIso = isos[i];
        s.displayDate = dates[i];
        s.hostname = "web-01";
        s.username = "admin";
        s.paths = {"/etc", "/srv/www"};
        s.tags = (i == 0) ? QStringList{"daily", "latest"} : QStringList{"daily"};
        snaps << s;
    }

    backend.setDemoState(mountRoot, repos, snaps, true);
    backend.navigateTo("/etc/nginx");
}

} // namespace

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("rewind");
    app.setApplicationVersion("0.1.0");

    // Matches the window to rewind.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("rewind");
    app.setWindowIcon(QIcon::fromTheme("rewind", QIcon(":/rewind.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    std::unique_ptr<QTemporaryDir> demoDir;
    if (app.arguments().contains("--demo")) {
        demoDir = std::make_unique<QTemporaryDir>();
        if (demoDir->isValid())
            setupDemoEnvironment(backend, *demoDir);
    }

    QQmlApplicationEngine engine;
    engine.addImageProvider("icon", new IconProvider);
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
