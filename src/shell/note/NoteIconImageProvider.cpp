#include "NoteIconImageProvider.h"

#include <QFile>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>

#include <algorithm>

NoteIconImageProvider::NoteIconImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage NoteIconImageProvider::requestImage(const QString &id, QSize *size,
                                           const QSize &requestedSize)
{
    if (size)
        *size = QSize();

    QString key = id;
    const int queryIndex = key.indexOf(QLatin1Char('?'));
    if (queryIndex >= 0)
        key.truncate(queryIndex);
    const QStringList parts = key.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.size() != 2)
        return QImage();

    static const QRegularExpression hexPattern(QStringLiteral("^[0-9A-Fa-f]{6}$"));
    static const QRegularExpression namePattern(QStringLiteral("^[a-z0-9-]+$"));
    const QString colorHex = parts.at(0);
    const QString iconName = parts.at(1);
    if (!hexPattern.match(colorHex).hasMatch() || !namePattern.match(iconName).hasMatch())
        return QImage();

    QSize target = requestedSize;
    if (!target.isValid() || target.width() <= 0 || target.height() <= 0)
        target = QSize(48, 48);
    target.setWidth(std::clamp(target.width(), 1, 512));
    target.setHeight(std::clamp(target.height(), 1, 512));

    static QMutex cacheMutex;
    static QHash<QString, QImage> cache;
    const QString cacheKey = QStringLiteral("%1@%2x%3")
                                 .arg(key)
                                 .arg(target.width())
                                 .arg(target.height());
    {
        QMutexLocker locker(&cacheMutex);
        const auto found = cache.constFind(cacheKey);
        if (found != cache.constEnd()) {
            if (size)
                *size = found->size();
            return *found;
        }
    }

    QFile file(QStringLiteral(":/icons/lucide/%1.svg").arg(iconName));
    if (!file.open(QIODevice::ReadOnly))
        return QImage();
    QByteArray svg = file.readAll();
    if (svg.isEmpty())
        return QImage();
    svg.replace("currentColor", QByteArray("#") + colorHex.toLatin1());

    QSvgRenderer renderer(svg);
    if (!renderer.isValid())
        return QImage();

    QImage image(target, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    renderer.render(&painter, QRectF(0, 0, target.width(), target.height()));
    painter.end();

    {
        QMutexLocker locker(&cacheMutex);
        if (cache.size() > 1024)
            cache.clear();
        cache.insert(cacheKey, image);
    }
    if (size)
        *size = target;
    return image;
}
