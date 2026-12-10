#pragma once
#include <QQuickImageProvider>

// image://docicon/<EXT>?sheet=#rrggbb&fold=#rrggbb&stroke=#aarrggbb&text=#rrggbb — Finder's document icon (a white
// sheet with a folded top-right corner and the extension printed on it), rasterised once per extension/size/colour
// set and shared through the QML pixmap cache. Same drawing as shell/dock/DocIcon.qml, but as one cached texture:
// the QML version is a Shape with a multisampled layer, i.e. an offscreen render target per file in a view, which
// made icon/list views stutter while scrolling folders full of documents.
class DocIconProvider : public QQuickImageProvider
{
public:
    DocIconProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
    // the drawing itself (public for tests)
    static QImage render(const QString &ext, int px, const QColor &sheet, const QColor &fold, const QColor &stroke,
                         const QColor &text, const QString &fontFamily);
};
