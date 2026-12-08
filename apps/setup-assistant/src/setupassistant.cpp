#include "setupassistant.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <pwd.h>
#include <unistd.h>

#ifndef SHELF_KEYD_HELPER_PATH
#define SHELF_KEYD_HELPER_PATH "/usr/lib/shelf/shelf-keyd-layout"
#endif

namespace
{
QString envOr(const char *var, const QString &fallback)
{
    const QByteArray v = qgetenv(var);
    return v.isEmpty() ? fallback : QString::fromLocal8Bit(v);
}
QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
const QString kPending = QStringLiteral("/setup-assistant.pending");
const QString kDone = QStringLiteral("/setup-assistant.done");
// PNG text tag on every picture Shelf writes: files without it are the owner's and get backed up first
const QString kTagKey = QStringLiteral("Software");
const QString kTagValue = QStringLiteral("Shelf Setup Assistant");
constexpr int kPictureSize = 512;
} // namespace

SetupAssistant::SetupAssistant(QObject *parent)
    : QObject(parent)
{
    m_layout = detectLayout(keydConf(), keydShare());
}

QString SetupAssistant::dataDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/shelf");
}

bool SetupAssistant::shouldAutostart(const QString &dir, bool shelfSession, QString *reason)
{
    auto no = [reason](const QString &why) {
        if (reason)
            *reason = why;
        return false;
    };
    if (!shelfSession)
        return no(QStringLiteral("not a Shelf session (SHELF_SESSION != 1)"));
    if (QFileInfo::exists(dir + kDone))
        return no(QStringLiteral("setup already done (%1)").arg(dir + kDone));
    if (!QFileInfo::exists(dir + kPending))
        return no(QStringLiteral("nothing pending (%1 missing)").arg(dir + kPending));
    if (reason)
        *reason = QStringLiteral("setup pending");
    return true;
}

bool SetupAssistant::finish()
{
    const QString dir = dataDir();
    QDir().mkpath(dir);
    QSaveFile done(dir + kDone);
    if (done.open(QIODevice::WriteOnly)) {
        done.write(QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8() + '\n');
        done.commit();
    }
    QFile::remove(dir + kPending);
    const bool ok = QFileInfo::exists(dir + kDone) && !QFileInfo::exists(dir + kPending);
    if (ok)
        Q_EMIT finished();
    return ok;
}

// ---------------------------------------------------------------- keyboard (keyd)

QString SetupAssistant::keydConf() const { return envOr("SHELF_KEYD_CONF", QStringLiteral("/etc/keyd/shelf.conf")); }
QString SetupAssistant::keydShare() const { return envOr("SHELF_KEYD_SHARE", QStringLiteral("/usr/share/shelf/keyd")); }
QString SetupAssistant::helper() const { return envOr("SHELF_KEYD_HELPER", QStringLiteral(SHELF_KEYD_HELPER_PATH)); }

QString SetupAssistant::pkexec() const
{
    const QString env = envOr("SHELF_PKEXEC", QString());
    if (!env.isEmpty())
        return env;
    for (const QString &p : {QStringLiteral("/usr/bin/pkexec"), QStringLiteral("/usr/sbin/pkexec")})
        if (QFileInfo(p).isExecutable())
            return p;
    return QStringLiteral("/usr/bin/pkexec");
}

bool SetupAssistant::validLayout(const QString &layout)
{
    return layout == u"pc" || layout == u"mac" || layout == u"off";
}

QString SetupAssistant::detectLayout(const QString &conf, const QString &shareDir)
{
    if (!QFileInfo::exists(conf))
        return QStringLiteral("off");
    const QByteArray now = readAll(conf);
    if (now == readAll(shareDir + QStringLiteral("/base.conf")))
        return QStringLiteral("pc");
    if (now == readAll(shareDir + QStringLiteral("/mac-layout.conf")))
        return QStringLiteral("mac");
    return QStringLiteral("custom");
}

bool SetupAssistant::canChangeKeyboard() const
{
    return QFileInfo(pkexec()).isExecutable() && QFileInfo(helper()).isExecutable();
}

bool SetupAssistant::keydLayoutsInstalled() const
{
    return QFileInfo::exists(keydShare() + QStringLiteral("/base.conf"))
        && QFileInfo::exists(keydShare() + QStringLiteral("/mac-layout.conf"));
}

QString SetupAssistant::keyboardCommand(const QString &layout) const
{
    return QStringLiteral("pkexec %1 %2").arg(helper(), validLayout(layout) ? layout : QStringLiteral("pc"));
}

bool SetupAssistant::setKeyboard(const QString &layout)
{
    if (!validLayout(layout) || m_proc)
        return false;
    if (!canChangeKeyboard()) {
        m_keyboardError = tr("Shelf can't ask for an administrator password here. Run this in Terminal: %1").arg(keyboardCommand(layout));
        Q_EMIT keyboardChanged();
        return false;
    }
    m_keyboardError.clear();
    m_proc = new QProcess(this);
    m_proc->setProgram(pkexec());
    m_proc->setArguments({helper(), layout});
    auto done = [this](int code, bool started) {
        QProcess *p = m_proc;
        m_proc = nullptr;
        const QString err = QString::fromLocal8Bit(p->readAllStandardError()).trimmed();
        p->deleteLater();
        m_layout = detectLayout(keydConf(), keydShare());
        if (!started)
            m_keyboardError = tr("Couldn't start pkexec.");
        else if (code == 126)
            m_keyboardError = tr("The change was cancelled.");
        else if (code == 127)
            m_keyboardError = tr("Not authorised to change the keyboard layout.");
        else if (code != 0)
            m_keyboardError = err.isEmpty() ? tr("Changing the keyboard layout failed (exit %1).").arg(code) : err;
        Q_EMIT keyboardChanged();
    };
    connect(m_proc, &QProcess::finished, this, [done](int code, QProcess::ExitStatus st) { done(st == QProcess::NormalExit ? code : -1, true); });
    connect(m_proc, &QProcess::errorOccurred, this, [this, done](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_proc)
            done(-1, false);
    });
    m_proc->start();
    Q_EMIT keyboardChanged();
    return true;
}

// ---------------------------------------------------------------- account picture

QString SetupAssistant::userName() const
{
    if (const passwd *pw = getpwuid(getuid())) {
        const QString gecos = QString::fromLocal8Bit(pw->pw_gecos).section(QLatin1Char(','), 0, 0).trimmed();
        if (!gecos.isEmpty())
            return gecos;
        return QString::fromLocal8Bit(pw->pw_name);
    }
    return QString::fromLocal8Bit(qgetenv("USER"));
}

QUrl SetupAssistant::userPicture() const
{
    const QString f = QDir::homePath() + QStringLiteral("/.face.icon");
    return QFileInfo(f).isFile() && QFileInfo(f).size() > 0 ? QUrl::fromLocalFile(f) : QUrl();
}

QVariantList SetupAssistant::userPictures() const
{
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QStringList dirs{
        envOr("SHELF_ASSETS", data + QStringLiteral("/shelf/apple-assets")) + QStringLiteral("/user-pictures"),   // shelf-assets import
        QDir::homePath() + QStringLiteral("/apple-assets/user-pictures"),                                      // install.sh's raw copy
    };
    QSet<QByteArray> formats;
    for (const QByteArray &f : QImageReader::supportedImageFormats())
        formats.insert(f.toLower());
    QList<QPair<QString, QString>> found;   // display name, file
    QSet<QString> seen;
    for (const QString &dir : dirs) {
        QList<QPair<QString, QString>> here;
        QDirIterator it(dir, QDir::Files | QDir::Readable, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QFileInfo fi(it.next());
            if (!formats.contains(fi.suffix().toLower().toLatin1()) || fi.path().contains(QStringLiteral("/raw")))
                continue;
            QString name = fi.completeBaseName().replace(QLatin1Char('-'), QLatin1Char(' ')).replace(QLatin1Char('_'), QLatin1Char(' '));
            bool start = true;
            for (QChar &c : name) {   // "red rose" -> "Red Rose"
                if (start && c.isLetter())
                    c = c.toUpper();
                start = c.isSpace();
            }
            here.append({name, fi.filePath()});
        }
        std::sort(here.begin(), here.end());
        for (const auto &p : std::as_const(here))
            if (!seen.contains(p.first.toLower())) {
                seen.insert(p.first.toLower());
                found.append(p);
            }
    }
    if (found.isEmpty()) {   // no Mac pictures: Plasma's FOSS avatars (mixing both sets looks odd)
        QDirIterator it(envOr("SHELF_SYSTEM_AVATARS", QStringLiteral("/usr/share/plasma/avatars")), QDir::Files | QDir::Readable,
                        QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QFileInfo fi(it.next());
            if (formats.contains(fi.suffix().toLower().toLatin1()) && !seen.contains(fi.completeBaseName().toLower())) {
                seen.insert(fi.completeBaseName().toLower());
                found.append({fi.completeBaseName(), fi.filePath()});
            }
        }
    }
    std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first.localeAwareCompare(b.first) < 0; });
    QVariantList out;
    for (const auto &[name, file] : std::as_const(found))
        out.append(QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("url"), QUrl::fromLocalFile(file)}});
    return out;
}

bool SetupAssistant::setUserPicture(const QUrl &source)
{
    QImageReader reader(source.isLocalFile() ? source.toLocalFile() : source.toString());
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull())
        return false;
    const int side = std::min(img.width(), img.height());
    img = img.copy((img.width() - side) / 2, (img.height() - side) / 2, side, side)
              .scaled(kPictureSize, kPictureSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
              .convertToFormat(QImage::Format_ARGB32);
    img.setText(kTagKey, kTagValue);

    const QString home = QDir::homePath();
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    bool ok = true;
    for (const QString &name : {QStringLiteral(".face.icon"), QStringLiteral(".face")}) {
        const QString target = home + QLatin1Char('/') + name;
        if (QFileInfo::exists(target) && QImageReader(target).text(kTagKey) != kTagValue) {
            const QString backup = dataDir() + QStringLiteral("/backup/") + stamp;
            QDir().mkpath(backup);
            QFile::remove(backup + QLatin1Char('/') + name);
            QFile::copy(target, backup + QLatin1Char('/') + name);
        }
        QSaveFile out(target);
        if (!out.open(QIODevice::WriteOnly) || !img.save(&out, "PNG") || !out.commit()) {
            ok = false;
            continue;
        }
        // SDDM runs as its own user and reads ~/.face.icon (install.sh grants it +x on the home folder)
        QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }
    ++m_pictureRevision;
    Q_EMIT pictureChanged();
    return ok;
}
