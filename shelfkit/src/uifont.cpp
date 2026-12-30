#include "uifont.h"
#include "../../shell/backend/inifile.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QStandardPaths>

#include <fontconfig/fontconfig.h>

using namespace Qt::StringLiterals;

namespace ShelfKit
{

static QString confFile() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/shell.conf"_s; }

UiFont *UiFont::instance()
{
    static UiFont *one = [] {
        auto *f = new UiFont;
        if (QCoreApplication::instance() && f->thread() != QCoreApplication::instance()->thread())
            f->moveToThread(QCoreApplication::instance()->thread());
        return f;
    }();
    return one;
}

UiFont::UiFont()
    : m_watch(new QFileSystemWatcher(this)), m_soon(this)
{
    // the file is replaced on every write, which ends a watch on it: its folder is watched
    m_soon.setSingleShot(true);
    m_soon.setInterval(40);
    connect(&m_soon, &QTimer::timeout, this, &UiFont::reload);
    connect(m_watch, &QFileSystemWatcher::directoryChanged, &m_soon, qOverload<>(&QTimer::start));
    reload();
}

void UiFont::follow()
{
    if (const QString dir = QFileInfo(confFile()).absolutePath(); m_watch->directories().isEmpty() && QFileInfo::exists(dir))
        m_watch->addPath(dir);
}

QString UiFont::installed(const QString &name)
{
    if (name.isEmpty() || QFontDatabase::hasFamily(name))
        return name;
    // Installed since this program started: Qt read the list once. fontconfig is asked anew, with a list of its own.
    if (FcConfig *now = FcInitLoadConfigAndFonts()) {
        FcPattern *want = FcPatternCreate();
        FcPatternAddString(want, FC_FAMILY, reinterpret_cast<const FcChar8 *>(name.toUtf8().constData()));
        FcObjectSet *what = FcObjectSetBuild(FC_FILE, nullptr);
        if (FcFontSet *found = FcFontList(now, want, what)) {
            for (int i = 0; i < found->nfont; ++i)
                if (FcChar8 *file = nullptr; FcPatternGetString(found->fonts[i], FC_FILE, 0, &file) == FcResultMatch)
                    QFontDatabase::addApplicationFont(QFile::decodeName(reinterpret_cast<const char *>(file)));
            FcFontSetDestroy(found);
        }
        FcObjectSetDestroy(what);
        FcPatternDestroy(want);
        FcConfigDestroy(now);
    }
    return QFontDatabase::hasFamily(name) ? name : QString();
}

void UiFont::reload()
{
    follow();
    const IniFile conf(confFile());
    const QString family = conf.value(u"Appearance/font"_s).toString(), fixed = conf.value(u"Appearance/fontFixed"_s).toString();
    if (family == m_wantFamily && fixed == m_wantFixed)
        return;
    m_wantFamily = family;
    m_wantFixed = fixed;
    const QString nowFamily = installed(family), nowFixed = installed(fixed);
    if (nowFamily == m_family && nowFixed == m_fixed)
        return;
    m_family = nowFamily;
    m_fixed = nowFixed;
    // A QML font names one family. These are the ones after it, for every font of that name in this program.
    if (!m_family.isEmpty() && QFont::substitutes(m_family).isEmpty())
        QFont::insertSubstitutions(m_family, {u"SF Pro Text"_s, u"SF Pro"_s, u"Inter"_s});
    if (!m_fixed.isEmpty() && QFont::substitutes(m_fixed).isEmpty())
        QFont::insertSubstitutions(m_fixed, {u"SF Mono"_s, u"JetBrains Mono"_s, u"SF Pro Text"_s});
    Q_EMIT changed();
}

static QStringList list(const QString &chosen, const QString &apple, const QString &last)
{
    QStringList out{chosen, apple, last};
    out.removeAll(QString());
    return out;
}

QStringList UiFont::text(const QString &apple, const QString &last) { return list(instance()->m_family, apple, last); }
qreal UiFont::tracking(qreal measured)
{
    static const bool apples = QFontDatabase::hasFamily(u"SF Pro Text"_s) || QFontDatabase::hasFamily(u"SF Pro"_s);
    return apples && instance()->m_family.isEmpty() ? measured : 0;
}

QStringList UiFont::code(const QString &apple, const QString &last) { return list(instance()->m_fixed, apple, last); }

} // namespace ShelfKit
