#include "iconprovider.h"

#include <QFile>
#include <QRegularExpression>

IconProvider::IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage IconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    const QStringList parts = id.split('/', Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return {};

    const QString name = parts.at(0);
    if (!QRegularExpression("^[a-z0-9-]+$").match(name).hasMatch())
        return {};

    QString hex = parts.size() >= 2 ? parts.at(1) : QStringLiteral("ffffff");
    if (!QRegularExpression("^[0-9a-fA-F]{6}([0-9a-fA-F]{2})?$").match(hex).hasMatch())
        hex = QStringLiteral("ffffff");

    QFile f(QString(":/icons/%1.svg").arg(name));
    if (!f.open(QIODevice::ReadOnly))
        return {};

    QByteArray svg = f.readAll();
    svg.replace("#000000", QByteArray("#") + hex.toUtf8());

    QImage img = QImage::fromData(svg, "SVG");
    if (img.isNull())
        return {};

    const QSize target = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(32, 32);
    if (img.size() != target)
        img = img.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    if (size)
        *size = img.size();
    return img;
}
