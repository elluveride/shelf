#pragma once
#include <QByteArray>
#include <QString>

// shelf-jarvis --picture FILE: the file as Jarvis may send it, on stdout. The daemon (agent/shelf_agent/pictures.py) runs it
// in a process of its own, so a picture that breaks its decoder breaks nothing else.
// A new image: upright, at most `longest` pixels on the long side, PNG or JPEG below 3.7 MB, nothing of the original's
// metadata (where and with what it was taken). Empty = not a picture that can be read.
QByteArray pictureForJarvis(const QString &path, int longest = 1568);
bool isPicture(const QString &path);   // by name, for the interface
