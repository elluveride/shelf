// shelf-icon-probe: answers what Shelf draws for a thing, from the same code the shell and apps use (shelfkit/src/icons.h).
// Reads one JSON object per line and prints one per line; used by tools/dev/icon-audit.py and its test. Not installed.
//   {"kind":"app","id":"org.kde.konsole","icon":"utilities-terminal","wm":""}   {"kind":"folder","path":"/etc","icon":""}
//   {"kind":"doc","file":"a.pdf","mime":""}   {"kind":"symbol","name":"gearshape"}   {"kind":"name","name":"finder"}
//   {"kind":"desktop","file":"/usr/share/applications/x.desktop"}
// With "out", "px" and "dark" it also writes the picture.
#include "filethumb.h"
#include "icons.h"
#include "providers.h"

#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <cstdio>

using namespace Qt::StringLiterals;
using ShelfKit::Icons;

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QTextStream in(stdin);
    while (!in.atEnd()) {
        const QJsonObject q = QJsonDocument::fromJson(in.readLine().toUtf8()).object();
        const QString kind = q[u"kind"_s].toString();
        QJsonObject a;
        QImage img;
        const int px = q[u"px"_s].toInt(128);
        const bool dark = q[u"dark"_s].toBool(), draw = q.contains(u"out"_s);
        QString name;
        if (kind == u"symbol") {
            const QString n = q[u"name"_s].toString();
            a[u"source"_s] = QFile::exists(u":/shelfkit/sf/"_s + n + u".svg"_s) ? u"sf"_s
                           : QFile::exists(u":/shelfkit/symbols/"_s + n + u".svg"_s) ? u"shelf"_s : u"missing"_s;
            if (draw)
                img = ShelfKit::SymbolProvider().requestImage(n + u"?c="_s + (dark ? u"%23ffffff"_s : u"%23000000"_s), nullptr, QSize(px, px));
        } else if (kind == u"doc") {
            const QString file = q[u"file"_s].toString(), mime = q[u"mime"_s].toString();
            const Icons::DocType t = Icons::docType(file, mime);
            a[u"type"_s] = t.id;
            a[u"source"_s] = !t.known || (t.art.isEmpty() && ShelfKit::SymbolProvider::symbolSvg(t.symbol).isEmpty()) ? u"generic"_s : u"doc"_s;
            if (draw)
                img = Icons::renderDoc(Icons::docKey(file, mime, px >= 48), px);
        } else if (kind == u"app") {
            name = Icons::forApp(q[u"id"_s].toString(), q[u"icon"_s].toString(), q[u"wm"_s].toString());
        } else if (kind == u"desktop") {
            name = Icons::forDesktopFile(q[u"file"_s].toString());
        } else if (kind == u"folder") {
            name = Icons::forFolder(q[u"path"_s].toString(), q[u"icon"_s].toString());
        } else {
            name = q[u"name"_s].toString();
        }
        if (!name.isEmpty()) {
            static const char *const sources[] = {"pack", "tile", "folder", "theme", "letter"};
            const Icons::Look l = Icons::look(name, dark);
            a[u"name"_s] = l.name;
            a[u"source"_s] = QString::fromLatin1(sources[int(l.source)]);
            a[u"file"_s] = l.file;
            a[u"pixels"_s] = l.pixels;
            a[u"treatment"_s] = l.treatment;
            if (draw)
                img = Icons::render(name, px, dark, q[u"full"_s].toBool());
        }
        if (draw)
            a[u"saved"_s] = img.save(q[u"out"_s].toString());
        std::printf("%s\n", QJsonDocument(a).toJson(QJsonDocument::Compact).constData());
        std::fflush(stdout);
    }
    return 0;
}
