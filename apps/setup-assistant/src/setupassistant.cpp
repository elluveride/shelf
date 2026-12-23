#include "setupassistant.h"
#include "userpicture.h"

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

QVariantList SetupAssistant::userPictures() const { return UserPicture::available(); }

bool SetupAssistant::setUserPicture(const QUrl &source)
{
    if (!UserPicture::save(source))
        return false;
    ++m_pictureRevision;
    Q_EMIT pictureChanged();
    return true;
}
