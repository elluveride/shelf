#pragma once
#include <QMap>
#include <QString>
#include <QVariantMap>

// A WireGuard configuration (wg-quick's .conf) as NetworkManager settings. NetworkManager's own importer (nmcli) can't be used: it adds
// the connection with autoconnect on, so the tunnel would be up the moment the file is chosen.
namespace WireGuardFile
{
using Settings = QMap<QString, QVariantMap>;
// name: the file's, without its ending. Empty = not a configuration; `problem` says why, never with a key in it.
Settings parse(const QByteArray &text, const QString &name, QString *problem);
QString interfaceName(const QString &name);   // what Linux takes: 15 plain characters
}
