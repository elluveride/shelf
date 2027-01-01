// The inspector's Open Files and Ports: what /proc/<pid>/fd points to, with the addresses of network connections.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

// One table of /proc/<pid>/net (tcp, tcp6, udp, udp6): socket inode -> "TCP 127.0.0.1:631 (listening)"
QHash<QByteArray, QString> parseSockets(const QByteArray &table, const QString &protocol);

// Folder it runs in, program, then the open files in order. Empty = not ours to read, or gone.
QStringList openFiles(qint64 pid, const QString &proc = QStringLiteral("/proc"));
