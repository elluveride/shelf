// Quick Look controller: the list of items, the current one, and everything the QML panel shows about it.
// The D-Bus API (org.shelf.QuickLook1, see README.md) is QuickLookAdaptor, a thin wrapper over the slots here.
#pragma once

#include <QDBusAbstractAdaptor>
#include <QObject>
#include <QQuickTextDocument>
#include <QSize>
#include <QStringList>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include "previewinfo.h"

class QuickLook : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("provided by shelf-quicklook")
    Q_PROPERTY(bool visible READ isVisible NOTIFY visibleChanged)
    Q_PROPERTY(int count READ count NOTIFY itemsChanged)
    Q_PROPERTY(int index READ index WRITE setIndex NOTIFY currentChanged)
    Q_PROPERTY(QUrl url READ url NOTIFY currentChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY currentChanged)
    Q_PROPERTY(QString kind READ kind NOTIFY currentChanged)
    Q_PROPERTY(QString mimeType READ mimeType NOTIFY currentChanged)
    Q_PROPERTY(QString kindText READ kindText NOTIFY currentChanged)
    Q_PROPERTY(QString detailText READ detailText NOTIFY currentChanged)
    Q_PROPERTY(QString modifiedText READ modifiedText NOTIFY currentChanged)
    Q_PROPERTY(QString iconName READ iconName NOTIFY currentChanged)
    Q_PROPERTY(QString appName READ appName NOTIFY currentChanged)
    Q_PROPERTY(QString text READ text NOTIFY currentChanged)
    // an image's size in pixels as shown (EXIF rotation applied), read from its header: the panel opens at its final
    // size instead of resizing once the picture has been decoded. Empty = unknown.
    Q_PROPERTY(QSize imageSize READ imageSize NOTIFY currentChanged)
    Q_PROPERTY(bool truncated READ truncated NOTIFY currentChanged)
    Q_PROPERTY(bool hasPdf READ hasPdf CONSTANT)
    Q_PROPERTY(bool hasMultimedia READ hasMultimedia CONSTANT)
    Q_PROPERTY(bool hasThumbnailer READ hasThumbnailer CONSTANT)
    Q_PROPERTY(bool hasHighlighter READ hasHighlighter CONSTANT)

public:
    explicit QuickLook(QObject *parent = nullptr);

    bool isVisible() const { return m_visible; }
    int count() const { return int(m_urls.size()); }
    int index() const { return m_index; }
    void setIndex(int i);
    QUrl url() const { return m_info.url; }
    QString fileName() const { return m_info.fileName; }
    QString kind() const { return QuickLookInfo::kindName(m_info.kind); }
    QString mimeType() const { return m_info.mimeType; }
    QString kindText() const { return m_info.kindText; }
    QString detailText() const { return QuickLookInfo::detailText(m_info); }
    QString modifiedText() const { return QuickLookInfo::modifiedText(m_info.modified); }
    QString iconName() const { return m_info.iconName; }
    QString appName() const { return m_appName; }
    QString text() const { return m_text; }
    bool truncated() const { return m_truncated; }
    QSize imageSize() const { return m_imageSize; }
    QStringList uris() const;
    QString currentUri() const { return m_info.url.toString(); }
    static bool hasPdf();
    static bool hasMultimedia();
    static bool hasThumbnailer();
    static bool hasHighlighter();
    void setTextLimit(qint64 bytes) { m_textLimit = bytes; }

public Q_SLOTS:
    void show(const QStringList &uris, int index);
    void hide();
    void toggle(const QStringList &uris, int index);
    void next();
    void previous();
    void openDefault();      // Cmd+Return / "Open with <App>"
    void copyFile() const;   // Share: file URL on the clipboard
    // Attach syntax highlighting (KSyntaxHighlighting, when built with it) to a TextEdit's document.
    void highlight(QQuickTextDocument *doc, bool dark);

Q_SIGNALS:
    void visibleChanged();
    void itemsChanged();
    void currentChanged();

private:
    void load();
    QList<QUrl> m_urls;
    int m_index = -1;
    bool m_visible = false;
    QuickLookInfo::Info m_info;
    QString m_appName;
    QString m_text;
    bool m_truncated = false;
    QSize m_imageSize;
    qint64 m_textLimit = 1 << 20;
};

// org.shelf.QuickLook1 on /QuickLook
class QuickLookAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.QuickLook1")
    Q_PROPERTY(bool Visible READ visible)
    Q_PROPERTY(QString CurrentUri READ currentUri)
    Q_PROPERTY(int CurrentIndex READ currentIndex)
public:
    explicit QuickLookAdaptor(QuickLook *ql);
    bool visible() const { return m_ql->isVisible(); }
    QString currentUri() const { return m_ql->currentUri(); }
    int currentIndex() const { return m_ql->index(); }
public Q_SLOTS:
    void Show(const QStringList &uris, int index) { m_ql->show(uris, index); }
    void Hide() { m_ql->hide(); }
    void Toggle(const QStringList &uris, int index) { m_ql->toggle(uris, index); }
Q_SIGNALS:
    void VisibilityChanged(bool visible);
    void CurrentChanged(const QString &uri, int index);
private:
    QuickLook *m_ql;
};
