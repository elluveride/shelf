#pragma once
// Files between Shelf's own programs, dragged or on the clipboard. Qt 6.12.1 offers "application/vnd.portal.filetransfer" beside the
// addresses, and a Qt program that receives them asks the document portal first, waits 10 ms for it, and on a busy computer hands
// out the portal's key instead of the addresses. Ours are therefore in a format of our own as well, and that one is read first.
#include <QMimeData>
#include <QStringList>
#include <QUrl>

namespace FileUrls
{
inline QString format() { return QStringLiteral("application/x-shelf-files"); }
inline QByteArray list(const QList<QUrl> &urls)
{
    QByteArray out;
    for (const QUrl &u : urls)
        out += u.toEncoded() + "\r\n";
    return out;
}
inline void set(QMimeData *data, const QList<QUrl> &urls)
{
    data->setUrls(urls);
    data->setData(format(), list(urls));
}
inline QList<QUrl> read(const QMimeData *data)
{
    QList<QUrl> out;
    if (data->hasFormat(format())) {
        const QList<QByteArray> lines = data->data(format()).split('\n');
        for (const QByteArray &line : lines)
            if (const QUrl u = QUrl::fromEncoded(line.trimmed()); u.isValid() && !u.scheme().isEmpty())
                out.append(u);
    }
    return out.isEmpty() ? data->urls() : out;
}
// the same for a QML drop: its urls and getDataAsString(format())
inline QStringList dropped(const QList<QUrl> &urls, const QString &own)
{
    QMimeData data;
    data.setUrls(urls);
    if (!own.isEmpty())
        data.setData(format(), own.toUtf8());
    QStringList out;
    const QList<QUrl> all = read(&data);
    for (const QUrl &u : all)
        out.append(u.toString());
    return out;
}
}
