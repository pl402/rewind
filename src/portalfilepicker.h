#pragma once

#include "filepicker.h"

#include <QDBusObjectPath>
#include <QVariantMap>

// Opens the native directory chooser via org.freedesktop.portal.FileChooser.
class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit PortalFilePicker(QObject *parent = nullptr);

    void pickDirectory(const QString &title,
                       const QString &startDir,
                       std::function<void(const QString &)> callback) override;

private slots:
    void onPortalResponse(uint response, const QVariantMap &results);

private:
    std::function<void(const QString &)> m_callback;
    QString m_activeRequestPath;
    int m_tokenCounter = 0;
};
