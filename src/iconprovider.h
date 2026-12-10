#pragma once

#include <QQuickImageProvider>

// Renders bundled monochrome SVG icons tinted with the requested hex color.
class IconProvider : public QQuickImageProvider {
public:
    IconProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
