#pragma once

#include <QQuickImageProvider>

/**
 * @brief Renders bundled Lucide SVG icons tinted with the note palette color.
 *
 * QML requests icons through "image://noteicon/<rrggbb>/<name>". The provider
 * reads the existing qrc SVG resources, replaces currentColor and returns an
 * ARGB QImage, which works on both GPU and software scene graph backends.
 */
class NoteIconImageProvider : public QQuickImageProvider
{
public:
    explicit NoteIconImageProvider();

    QImage requestImage(const QString &id, QSize *size,
                        const QSize &requestedSize) override;
};
