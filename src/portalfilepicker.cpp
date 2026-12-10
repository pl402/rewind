#include "portalfilepicker.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QGuiApplication>
#include <QUrl>

PortalFilePicker::PortalFilePicker(QObject *parent) : FilePicker(parent) {}

void PortalFilePicker::pickDirectory(const QString &title,
                                     const QString &startDir,
                                     std::function<void(const QString &)> callback) {
    m_callback = std::move(callback);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (m_callback) {
            auto cb = std::move(m_callback);
            m_callback = nullptr;
            cb(QString());
        }
        return;
    }

    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect("org.freedesktop.portal.Desktop",
                       m_activeRequestPath,
                       "org.freedesktop.portal.Request",
                       "Response",
                       this,
                       SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    QVariantMap options;
    options.insert("directory", true);
    options.insert("modal", true);
    options.insert("handle_token", QString("rewind_%1").arg(++m_tokenCounter));
    if (!startDir.isEmpty() && QDir(startDir).exists()) {
        options.insert("current_folder", QDir::toNativeSeparators(startDir).toUtf8() + '\0');
    }

    QDBusInterface portal("org.freedesktop.portal.Desktop",
                          "/org/freedesktop/portal/desktop",
                          "org.freedesktop.portal.FileChooser",
                          bus,
                          this);

    QDBusPendingCall call = portal.asyncCall("OpenFile", QString(), title, options);
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, bus](QDBusPendingCallWatcher *w) mutable {
        w->deleteLater();
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            if (m_callback) {
                auto cb = std::move(m_callback);
                m_callback = nullptr;
                cb(QString());
            }
            return;
        }
        m_activeRequestPath = reply.value().path();
        const bool connected = bus.connect("org.freedesktop.portal.Desktop",
                                           m_activeRequestPath,
                                           "org.freedesktop.portal.Request",
                                           "Response",
                                           this,
                                           SLOT(onPortalResponse(uint,QVariantMap)));
        if (!connected && m_callback) {
            m_activeRequestPath.clear();
            auto cb = std::move(m_callback);
            m_callback = nullptr;
            cb(QString());
        }
    });
}

void PortalFilePicker::onPortalResponse(uint response, const QVariantMap &results) {
    if (!m_activeRequestPath.isEmpty()) {
        QDBusConnection::sessionBus().disconnect("org.freedesktop.portal.Desktop",
                                                 m_activeRequestPath,
                                                 "org.freedesktop.portal.Request",
                                                 "Response",
                                                 this,
                                                 SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    auto cb = std::move(m_callback);
    m_callback = nullptr;
    if (!cb)
        return;

    if (response != 0) {
        cb(QString());
        return;
    }

    const QStringList uris = results.value("uris").toStringList();
    if (uris.isEmpty()) {
        cb(QString());
        return;
    }

    const QUrl url(uris.constFirst());
    cb(url.isLocalFile() ? url.toLocalFile() : QString());
}
