#include "overlay.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QQuickWindow>
#include <QScreen>
#include <QTemporaryFile>
#include <QtConcurrent>

#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

Overlay::Overlay(QObject *parent)
    : QObject(parent)
{
    for (const QString &folder : folders()) {
        QDirIterator it(folder, {u"*.png"_s, u"*.jpg"_s, u"*.jpeg"_s}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            m_files << it.next();
    }
    // the macOS 27 stills first, they are what is compared with
    std::sort(m_files.begin(), m_files.end(), [](const QString &a, const QString &b) {
        const bool x = a.contains(u"/27/"), y = b.contains(u"/27/");
        return x != y ? x : a < b;
    });
    for (const QString &f : std::as_const(m_files))
        m_names << QFileInfo(f).completeBaseName().remove(u"27-Golden-Gate-"_s);
    m_again.setSingleShot(true);
    m_again.setInterval(400);
    connect(&m_again, &QTimer::timeout, this, &Overlay::capture);
    connect(this, &Overlay::changed, this, [this] {
        if (m_mode == u"difference" && m_shown && !m_still.isNull())
            m_again.start(60);
        else
            m_again.stop();
    });
    connect(&m_work, &QFutureWatcher<Placement::Difference>::finished, this, [this] {
        m_difference = m_work.result();
        m_busy = false;
        ++m_frame;
        Q_EMIT differenceChanged();
        if (m_mode == u"difference" && m_shown)
            m_again.start(400);
    });
}

Overlay::~Overlay()
{
    if (!m_script.isEmpty())
        QDBusInterface(u"org.kde.KWin"_s, u"/Scripting"_s, u"org.kde.kwin.Scripting"_s).call(u"unloadScript"_s, m_script);
}

QStringList Overlay::folders()
{
    if (const QString f = qEnvironmentVariable("SHELF_STILLS"); !f.isEmpty())
        return f.split(u':', Qt::SkipEmptyParts);
    for (const QString &f : QStringList{QStringLiteral(SHELF_STILLS), QDir::homePath() + u"/shelf/design/reference-pack/web"_s})
        if (QFileInfo(f).isDir())
            return {f};
    return {};
}

QRectF Overlay::rect() const
{
    if (!m_screen || m_still.isNull())
        return {};
    Placement::Anchor a;
    Placement::anchorFrom(m_anchor, a);
    const double dpr = m_screen->devicePixelRatio();
    const QRectF r = Placement::rect(QSizeF(m_still.size()) / 2, m_scale, a, m_nudge, (QSizeF(m_screen->size()) * dpr).toSize(), dpr);
    return {r.topLeft() / dpr, r.size() / dpr};
}

QString Overlay::result() const
{
    if (!m_captured)
        return tr("grey = the same");
    return m_frame ? tr("%1 of 255 on average, %2 % of the pixels off by more than 8").arg(m_difference.mean, 0, 'f', 1).arg(100 * m_difference.off, 0, 'f', 1) : QString();
}

void Overlay::setScreen(QScreen *screen)
{
    if (m_screen == screen)
        return;
    if (m_screen)
        m_screen->disconnect(this);
    m_screen = screen;
    if (screen) {
        connect(screen, &QScreen::geometryChanged, this, &Overlay::changed);
        connect(screen, &QScreen::physicalDotsPerInchChanged, this, &Overlay::changed);
    }
    Q_EMIT changed();
}

bool Overlay::load(const QString &wanted, const QString &cwd, QString &error)
{
    QString file = QDir(cwd.isEmpty() ? QDir::currentPath() : cwd).absoluteFilePath(wanted);
    if (!QFileInfo(file).isFile()) {
        // a piece of the name: the whole name first, then one that starts with it, then the shortest that has it
        int best = -1, rank = 0;
        for (int i = 0; i < m_names.size(); ++i) {
            const QString &n = m_names[i];
            if (!n.contains(wanted, Qt::CaseInsensitive))
                continue;
            const int r = n.compare(wanted, Qt::CaseInsensitive) == 0 ? 0 : (n.startsWith(wanted, Qt::CaseInsensitive) ? 1000 : 2000) + int(n.size());
            if (best < 0 || r < rank) {
                best = i;
                rank = r;
            }
        }
        if (best < 0) {
            error = tr("No still called “%1”. `shelf-overlay list` shows them.").arg(wanted);
            return false;
        }
        file = m_files[best];
    }
    QImage i(file);
    if (i.isNull()) {
        error = tr("%1 can't be read as a picture.").arg(file);
        return false;
    }
    m_still = i.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_file = file;
    const int k = int(m_files.indexOf(file));
    m_name = k < 0 ? QFileInfo(file).fileName() : m_names[k];
    m_frame = 0;
    return true;
}

void Overlay::step(int by)
{
    if (m_files.isEmpty())
        return;
    const int n = int(m_files.size()), k = int(m_files.indexOf(m_file));
    QString error;
    load(m_files[k < 0 ? 0 : (k + by + n) % n], {}, error);
    Q_EMIT changed();
}

void Overlay::choose(const QString &name)
{
    QString error;
    load(name, {}, error);
    Q_EMIT changed();
}

void Overlay::close() { QCoreApplication::quit(); }

QString Overlay::status() const
{
    const QRectF r = rect();
    return u"%1  opacity %2  scale %3  nudge %4,%5  anchor %6  mode %7  at %8,%9 %10x%11"_s.arg(m_name.isEmpty() ? u"(no still)"_s : m_name)
               .arg(m_strength).arg(m_scale).arg(m_nudge.x()).arg(m_nudge.y()).arg(m_anchor, m_mode)
               .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())
        + (m_mode == u"difference" && m_frame ? u"\ndifference: "_s + result() : QString());
}

QString Overlay::run(const QStringList &args, const QString &cwd)
{
    QString out;
    const auto number = [](QString v, double &to) {
        const bool percent = v.endsWith(u'%');
        if (percent)
            v.chop(1);
        bool ok = false;
        const double d = v.toDouble(&ok) / (percent ? 100 : 1);
        if (ok)
            to = d;
        return ok;
    };
    const auto point = [](const QString &v, QPoint &to) {
        const QStringList p = v.split(u',');
        bool a = false, b = false;
        const QPoint q(p.value(0).toInt(&a), p.value(1).toInt(&b));
        if (p.size() == 2 && a && b)
            to = q;
        return p.size() == 2 && a && b;
    };
    for (int i = 0; i < args.size(); ++i) {
        const QString a = args[i];
        const auto bad = [&](const QString &value) { out += tr("%1: can't use “%2”\n").arg(a, value); };
        if (a == u"off") {
            QTimer::singleShot(0, this, &Overlay::close);
        } else if (a == u"list") {
            out += m_names.join(u'\n') + u'\n';
        } else if (a == u"status") {
            out += status() + u'\n';
        } else if (a == u"--show" || a == u"--hide") {
            m_shown = a == u"--show";
        } else if (!a.startsWith(u"--")) {
            QString error;
            if (!load(a, cwd, error))
                out += error + u'\n';
        } else {
            const QString v = args.value(++i);
            double d = 0;
            QPoint p;
            Placement::Anchor anchor;
            if (a == u"--opacity" && number(v, d))
                m_strength = std::clamp(d, 0.0, 1.0);
            else if (a == u"--scale" && v == u"fit" && m_screen && !m_still.isNull())
                m_scale = m_screen->size().width() / (m_still.width() / 2.0);
            else if (a == u"--scale" && number(v, d) && d > 0)
                m_scale = std::clamp(d, 0.05, 20.0);
            else if (a == u"--grow" && number(v, d))
                m_scale = std::clamp(m_scale + d, 0.05, 20.0);
            else if (a == u"--nudge" && point(v, p))
                m_nudge += p;
            else if (a == u"--at" && point(v, p))
                m_nudge = p;
            else if (a == u"--anchor" && Placement::anchorFrom(v, anchor)) {
                m_anchor = v;
                m_nudge = {};
            } else if (a == u"--mode" && (v == u"blend" || v == u"difference" || v == u"blink"))
                m_mode = v;
            else if (a == u"--gain" && number(v, d))
                m_gain = std::clamp(int(d), 1, 32);
            else if (a == u"--panel" && (v == u"on" || v == u"off"))
                m_panel = v == u"on";
            else
                bad(v);
        }
    }
    Q_EMIT changed();
    return out;
}

void Overlay::attach(QQuickWindow *, QQuickWindow *)
{
    if (QGuiApplication::platformName().startsWith("wayland"_L1))
        QTimer::singleShot(300, this, &Overlay::keepOnTop);
}

// Spotlight, menus and Control Center are overlays too, and the last one that opened lies on top. A client can't raise itself, a
// KWin script can; it goes away with this process.
void Overlay::keepOnTop()
{
    QTemporaryFile f(QDir::tempPath() + u"/shelf-overlay-XXXXXX.js"_s);
    if (!f.open())
        return;
    m_script = u"shelf-overlay-%1"_s.arg(QCoreApplication::applicationPid());
    f.write("const mine = (w) => w && w.pid == " + QByteArray::number(QCoreApplication::applicationPid()) + ";\n"
            "function up() { const l = workspace.windowList().filter(mine).sort((a, b) => b.width * b.height - a.width * a.height);\n"
            "  for (const w of l) workspace.raiseWindow(w); }\n"
            "workspace.windowAdded.connect((w) => { if (!mine(w)) up() });\n"
            // a crash or Ctrl+C runs no destructor: the script takes itself out with the last window
            "workspace.windowRemoved.connect((w) => { if (mine(w) && !workspace.windowList().some((o) => o !== w && mine(o)))\n"
            "  callDBus('org.kde.KWin', '/Scripting', 'org.kde.kwin.Scripting', 'unloadScript', '" + m_script.toLatin1() + "') });\n"
            "up();\n");
    f.close();
    f.setAutoRemove(false);
    QDBusInterface scripting(u"org.kde.KWin"_s, u"/Scripting"_s, u"org.kde.kwin.Scripting"_s);
    const QDBusReply<int> id = scripting.call(u"loadScript"_s, f.fileName(), m_script);
    if (id.isValid() && id.value() >= 0)
        QDBusInterface(u"org.kde.KWin"_s, u"/Scripting/Script%1"_s.arg(id.value()), u"org.kde.kwin.Script"_s).call(u"run"_s);
    QTimer::singleShot(2000, this, [name = f.fileName()] { QFile::remove(name); });
}

// The display without this program's own surfaces (KWin leaves the caller's windows out).
void Overlay::capture()
{
    if (m_busy || !m_screen || m_still.isNull() || !m_captured)
        return;
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0)
        return;
    m_busy = true;
    QDBusMessage msg = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/org/kde/KWin/ScreenShot2"_s, u"org.kde.KWin.ScreenShot2"_s, u"CaptureScreen"_s);
    msg.setArguments({m_screen->name(), QVariantMap{{u"native-resolution"_s, true}, {u"hide-caller-windows"_s, true}},
                      QVariant::fromValue(QDBusUnixFileDescriptor(fds[1]))});
    ::close(fds[1]);
    // KWin writes while we read; the size comes with the reply
    auto data = QtConcurrent::run([fd = fds[0]] {
        QByteArray all, chunk(1 << 20, Qt::Uninitialized);
        for (ssize_t n; (n = ::read(fd, chunk.data(), size_t(chunk.size()))) > 0;)
            all.append(chunk.constData(), n);
        ::close(fd);
        return all;
    });
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 5000), this);
    msg = {};   // holds a copy of the pipe's end: the reader would never see its end
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, data]() mutable {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *w;
        if (reply.isError()) {
            m_busy = false;
            m_captured = false;
            qWarning("shelf-overlay: no picture of the display (%s); difference shows live grey instead", qPrintable(reply.error().message()));
            Q_EMIT differenceChanged();
            return;
        }
        const QVariantMap m = reply.value();
        data.then(this, [this, m](const QByteArray &raw) {
            const int width = m[u"width"_s].toInt(), height = m[u"height"_s].toInt(), stride = m[u"stride"_s].toInt();
            if (width <= 0 || height <= 0 || raw.size() < qsizetype(stride) * height) {
                m_busy = false;
                return;
            }
            compare(QImage(reinterpret_cast<const uchar *>(raw.constData()), width, height, stride, QImage::Format(m[u"format"_s].toInt())).copy());
        });
    });
}

void Overlay::compare(const QImage &live)
{
    const double dpr = double(live.width()) / m_screen->size().width();
    const QRectF r = rect();
    m_work.setFuture(QtConcurrent::run([live, still = m_still, at = QRectF(r.topLeft() * dpr, r.size() * dpr), gain = m_gain] {
        return Placement::difference(live, still, at, gain);
    }));
}
