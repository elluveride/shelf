#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

// What Spotlight's preview pane shows for the selected file (Space, IDEA.md 5.4). Everything that touches the disk runs
// on a thread of its own, a little after the selection has come to rest, so typing and the arrow keys never wait for it;
// an answer for a file that is no longer selected is dropped. Pictures are decoded by the scene's own image loaders.
class FilePreview : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl url READ url WRITE setUrl NOTIFY urlChanged)
    // {url, name, kind, kindText, size, modified, where, dimensions, text, entries: [{name, url, folder, isImage}], more};
    // kind: image | picture (video and PDF: image://filethumb) | text | folder | icon | missing. Kept until the next is ready.
    Q_PROPERTY(QVariantMap info READ info NOTIFY infoChanged)

public:
    explicit FilePreview(QObject *parent = nullptr);
    ~FilePreview() override;
    QUrl url() const { return m_url; }
    void setUrl(const QUrl &url);
    QVariantMap info() const { return m_info; }

    static QVariantMap read(const QUrl &url);   // blocking; for the worker thread and the test

Q_SIGNALS:
    void urlChanged();
    void infoChanged();

private:
    void load();
    QUrl m_url;
    QVariantMap m_info;
    QTimer m_rest;
    QThreadPool m_pool;
    quint64 m_turn = 0;
};
