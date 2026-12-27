#include "pointertheme.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QTemporaryDir>
#include <QtEndian>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace PointerTheme
{

static const QString s_prefix = u"ShelfPointer-"_s;

QString nameFor(const QColor &fill, const QColor &outline)
{
    return s_prefix + fill.name().mid(1) + u'-' + outline.name().mid(1);
}

static quint32 recolour(quint32 argb, const QColor &fill, const QColor &outline)
{
    const float a = (argb >> 24) / 255.f;
    if (a <= 0)
        return argb;
    const float r = ((argb >> 16) & 255) / 255.f / a, g = ((argb >> 8) & 255) / 255.f / a, b = (argb & 255) / 255.f / a;
    const float most = std::max({r, g, b}), least = std::min({r, g, b});
    if (most - least > 0.12f)
        return argb;
    const float light = std::clamp((most + least) / 2, 0.f, 1.f);
    // black that is see-through is the drop shadow, not the pointer
    const float solid = std::clamp((a - 0.45f) / 0.35f, 0.f, 1.f);
    const auto mix = [&](float dark, float bright) {
        return quint32(std::lround(std::clamp((dark * solid * (1 - light) + bright * light) * a, 0.f, a) * 255));
    };
    return (argb & 0xff000000u) | mix(fill.redF(), outline.redF()) << 16 | mix(fill.greenF(), outline.greenF()) << 8 | mix(fill.blueF(), outline.blueF());
}

QByteArray recoloured(const QByteArray &file, const QColor &fill, const QColor &outline)
{
    // Xcursor: "Xcur", header size, version, count, then count * (type, subtype, position); a picture (0xfffd0002) is
    // header size, type, size, version, width, height, xhot, yhot, delay, width * height premultiplied ARGB
    QByteArray out = file;
    auto *d = reinterpret_cast<uchar *>(out.data());
    const quint64 size = quint64(out.size());
    const auto at = [&](quint64 pos) { return qFromLittleEndian<quint32>(d + pos); };
    if (size < 16 || !file.startsWith("Xcur"))
        return {};
    const quint64 toc = at(4), count = at(12);
    if (count > 10000 || toc + count * 12 > size)
        return {};
    for (quint64 i = 0; i < count; ++i) {
        const quint64 entry = toc + i * 12, pos = at(entry + 8);
        if (at(entry) != 0xfffd0002u)
            continue;
        if (pos + 36 > size)
            return {};
        const quint64 pixels = pos + at(pos), n = quint64(at(pos + 16)) * at(pos + 20);
        if (n > 1024 * 1024 || pixels + n * 4 > size)
            return {};
        for (quint64 p = 0; p < n; ++p)
            qToLittleEndian(recolour(at(pixels + p * 4), fill, outline), d + pixels + p * 4);
    }
    return out;
}

static bool put(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.flush();
}

QString create(const QString &source, const QString &icons, const QColor &fill, const QColor &outline)
{
    const QString name = nameFor(fill, outline), target = icons + u'/' + name;
    if (QFileInfo::exists(target + u"/cursors"_s))
        return name;
    const QFileInfoList files = QDir(source + u"/cursors"_s).entryInfoList(QDir::Files);
    if (files.isEmpty() || !QDir().mkpath(icons))
        return {};
    QTemporaryDir made(icons + u"/.shelf-pointer-XXXXXX"_s);   // beside the target: renamed in one step
    if (!made.isValid() || !QDir(made.path()).mkdir(u"cursors"_s))
        return {};
    QHash<QByteArray, QString> done;   // the theme holds most pictures under many names
    for (const QFileInfo &i : files) {
        QFile f(i.filePath());
        if (!f.open(QIODevice::ReadOnly))
            return {};
        const QByteArray data = f.readAll(), key = QCryptographicHash::hash(data, QCryptographicHash::Sha1);
        const QString to = made.filePath(u"cursors/"_s + i.fileName());
        if (const QString same = done.value(key); !same.isEmpty()) {
            if (!QFile::link(same, to))
                return {};
            continue;
        }
        const QByteArray changed = recoloured(data, fill, outline);
        if (!put(to, changed.isEmpty() ? data : changed))
            return {};
        done.insert(key, i.fileName());
    }
    if (!put(made.filePath(u"index.theme"_s), "[Icon Theme]\nName=Shelf pointer\nHidden=true\nInherits=Shelf\n"))
        return {};
    made.setAutoRemove(false);
    if (!QFile::setPermissions(made.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther)
        || !QDir().rename(made.path(), target)) {
        QDir(made.path()).removeRecursively();
        return {};
    }
    return name;
}

void removeOthers(const QString &icons, const QString &keep)
{
    const QStringList ours = QDir(icons).entryList({s_prefix + u'*'}, QDir::Dirs | QDir::NoSymLinks | QDir::NoDotAndDotDot);
    for (const QString &d : ours)
        if (d != keep)
            QDir(icons + u'/' + d).removeRecursively();
}

}
