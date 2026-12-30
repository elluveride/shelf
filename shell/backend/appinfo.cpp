#include "appinfo.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QWindow>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QXmlStreamReader>

#include "apps.h"

#ifdef SHELF_ABOUT_SHADOW
#include "windowshadow.h"
#endif

using namespace Qt::StringLiterals;

namespace {
// "Key   : value" / "   Key: value" lines
QString field(const QString &text, const QString &key)
{
    const QRegularExpression re(u"^\\s*"_s + QRegularExpression::escape(key) + u"\\s*:\\s*(.+?)\\s*$"_s,
                                QRegularExpression::MultilineOption);
    return re.match(text).captured(1);
}
}

QString AppInfo::displayVersion(const QString &v)
{
    QString s = v;
    static const QRegularExpression epoch(u"^\\d+:"_s), rel(u"-[\\d.]+$"_s), build(u"^(\\d+\\.\\d+\\.\\d+)\\.((?:r\\d+\\.)?[0-9a-f]{7,40})$"_s);
    s.remove(epoch).remove(rel);
    if (const auto m = build.match(s); m.hasMatch())   // Shelf's own packages: 0.8.39.5d8e7a4 (0.1.0.r839.5d8e7a4 up to that one)
        return m.captured(1) + u" ("_s + m.captured(2) + u')';
    return s;
}

AppInfo::Facts AppInfo::parsePacman(const QString &qi)
{
    Facts f;
    f.version = displayVersion(field(qi, u"Version"_s));
    f.license = field(qi, u"Licenses"_s).simplified();
    if (f.license == u"None" || f.license.startsWith(u"custom", Qt::CaseInsensitive)
        || f.license.startsWith(u"LicenseRef-", Qt::CaseInsensitive) || f.license == u"unknown")
        f.license.clear();
    return f;
}

AppInfo::Facts AppInfo::parseFlatpak(const QString &info)
{
    Facts f;
    f.version = field(info, u"Version"_s);
    f.license = field(info, u"License"_s);
    if (f.license.startsWith(u"LicenseRef-", Qt::CaseInsensitive))
        f.license.clear();
    return f;
}

AppInfo::Facts AppInfo::parseMetainfo(const QByteArray &xml)
{
    Facts f;
    QXmlStreamReader r(xml);
    if (!r.readNextStartElement() || r.name() != u"component")
        return f;
    while (r.readNextStartElement()) {
        const bool translated = r.attributes().hasAttribute(u"xml:lang"_s);
        if (r.name() == u"developer_name" && !translated) {
            const QString t = r.readElementText(QXmlStreamReader::SkipChildElements).simplified();
            if (f.developer.isEmpty())
                f.developer = t;
        } else if (r.name() == u"developer") {
            while (r.readNextStartElement()) {
                if (r.name() == u"name" && !r.attributes().hasAttribute(u"xml:lang"_s))
                    f.developer = r.readElementText(QXmlStreamReader::SkipChildElements).simplified();
                else
                    r.skipCurrentElement();
            }
        } else if (r.name() == u"project_license") {
            f.license = r.readElementText(QXmlStreamReader::SkipChildElements).simplified();
            if (f.license.startsWith(u"LicenseRef-", Qt::CaseInsensitive))
                f.license.clear();
        } else {
            r.skipCurrentElement();
        }
    }
    return f;   // releases are what upstream shipped, not what is installed: never the version
}

QString AppInfo::desktopKey(const QString &file, const QString &key)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    bool main = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith(u'['))
            main = line == u"[Desktop Entry]";
        else if (main && line.section(u'=', 0, 0).trimmed() == key)
            return line.section(u'=', 1).trimmed();
    }
    return {};
}

QStringList AppInfo::metainfoCandidates(const QString &desktopFile)
{
    const QString real = QFileInfo(desktopFile).canonicalFilePath();
    const QString suffix = u"/share/applications/"_s;
    const qsizetype at = real.lastIndexOf(suffix);
    if (at < 0)
        return {};
    QString prefix = real.left(at);
    if (prefix.endsWith(u"/export"))   // a Flatpak's exported entry: its files are next to export/
        prefix = prefix.chopped(6) + u"files"_s;
    const QString id = QFileInfo(real).completeBaseName();
    QStringList out;
    for (const QString &dir : {u"/share/metainfo/"_s, u"/share/appdata/"_s})
        for (const QString &end : {u".metainfo.xml"_s, u".appdata.xml"_s, u".desktop.metainfo.xml"_s, u".desktop.appdata.xml"_s})
            out << prefix + dir + id + end;
    return out;
}

void AppInfo::run(const QString &program, const QStringList &args, std::function<void(const QString &)> done)
{
    const QString exe = QStandardPaths::findExecutable(program);
    if (exe.isEmpty())
        return;
    auto *p = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(u"LC_ALL"_s, u"C"_s);   // the field names are parsed
    p->setProcessEnvironment(env);
    p->setStandardInputFile(QProcess::nullDevice());
    p->setStandardErrorFile(QProcess::nullDevice());
    QTimer::singleShot(5000, p, [p] { p->kill(); });
    connect(p, &QProcess::finished, this, [this, p, done, generation = m_generation](int code, QProcess::ExitStatus st) {
        p->deleteLater();
        if (generation == m_generation && st == QProcess::NormalExit && code == 0)
            done(QString::fromUtf8(p->readAllStandardOutput()));
    });
    connect(p, &QProcess::errorOccurred, p, [p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            p->deleteLater();
    });
    p->start(exe, args);
}

void AppInfo::merge(const Facts &f)
{
    const Facts old = m_facts;
    if (m_facts.version.isEmpty()) m_facts.version = f.version;
    if (m_facts.developer.isEmpty()) m_facts.developer = f.developer;
    if (m_facts.license.isEmpty()) m_facts.license = f.license;
    if (!(m_facts == old))
        Q_EMIT changed();
}

void AppInfo::askPacman(const QString &file)
{
    run(u"pacman"_s, {u"-Qqo"_s, u"--"_s, file}, [this](const QString &out) {
        const QString pkg = out.section(u'\n', 0, 0).trimmed();
        if (!pkg.isEmpty())
            run(u"pacman"_s, {u"-Qi"_s, u"--"_s, pkg}, [this](const QString &qi) { merge(parsePacman(qi)); });
    });
}

void AppInfo::show(const QString &appId, const QString &desktopFile, const QString &name, const QString &icon)
{
    ++m_generation;
    m_name = name;
    m_icon = icon;
    m_facts = {};
    m_copyright.clear();
    const bool shelf = appId.isEmpty() || appId.startsWith(u"org.shelf.");
    if (shelf) {
        m_copyright = u"Copyright \u00a9 2026 Shelf.\nAll rights reserved."_s;
        m_facts.version = QStringLiteral(SHELF_VERSION);   // the package adds the build
        if (QCoreApplication::applicationDirPath() == u"/usr/bin")   // a dev build isn't the installed package
            run(u"pacman"_s, {u"-Q"_s, u"--"_s, u"shelf-shell"_s}, [this](const QString &out) {
            const QString v = displayVersion(out.trimmed().section(u' ', 1, 1));
            if (!v.isEmpty()) {
                m_facts.version = v;
                Q_EMIT changed();
            }
        });
    } else if (const QString flatpak = desktopKey(desktopFile, u"X-Flatpak"_s); !flatpak.isEmpty()) {
        run(u"flatpak"_s, {u"info"_s, u"--"_s, flatpak}, [this](const QString &out) { merge(parseFlatpak(out)); });
    } else {
        m_facts.version = desktopKey(desktopFile, u"X-AppImage-Version"_s);
        // the desktop file's package; for one in the home folder (or none at all), the program's
        QString file = QFileInfo(desktopFile).canonicalFilePath();
        if (!file.startsWith(u"/usr/") && !file.startsWith(u"/opt/")) {
            const QStringList exec = AppsModel::execArgs(desktopKey(desktopFile, u"Exec"_s));
            const QString program = exec.isEmpty() ? appId : exec.first();
            file = QFileInfo(program.startsWith(u'/') ? program : QStandardPaths::findExecutable(program)).canonicalFilePath();
        }
        if (!file.isEmpty())
            askPacman(file);
    }
    if (!shelf)
        for (const QString &c : metainfoCandidates(desktopFile)) {
            QFile f(c);
            if (f.open(QIODevice::ReadOnly)) {
                merge(parseMetainfo(f.readAll()));
                break;
            }
        }
    m_open = true;
    Q_EMIT changed();
    Q_EMIT shown();
}

void AppInfo::close()
{
    if (!m_open)
        return;
    m_open = false;
    ++m_generation;
    Q_EMIT changed();
}

void AppInfo::addShadow(QWindow *w)
{
#ifdef SHELF_ABOUT_SHADOW
    if (w)
        new ShelfWindowShadow(w);
#else
    Q_UNUSED(w)
#endif
}
