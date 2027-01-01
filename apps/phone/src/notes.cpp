#include "notes.h"
#include "protocol.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>

#include <algorithm>

using namespace Qt::StringLiterals;

static const QString kService = u"org.freedesktop.Notifications"_s, kPath = u"/org/freedesktop/Notifications"_s;

Notes::Notes(const QString &folder, QObject *parent)
    : QObject(parent), m_folder(folder), m_bus(QDBusConnection::sessionBus())
{
    m_refill.start();
    m_bus.connect(kService, kPath, kService, u"NotificationClosed"_s, this, SLOT(onClosed(uint,uint)));
    m_bus.connect(kService, kPath, kService, u"ActionInvoked"_s, this, SLOT(onAction(uint,QString)));
    m_bus.connect(kService, kPath, kService, u"NotificationReplied"_s, this, SLOT(onReplied(uint,QString)));
    QDir(m_folder).removeRecursively();   // left by one that was killed
}

Notes::~Notes()
{
    clear();
}

QString Notes::plain(const QString &text)
{
    QString out;
    for (const QString &line : text.split(u'\n'))
        if (const QString l = phone::oneLine(line); !l.isEmpty())
            out += (out.isEmpty() ? QString() : u"<br>"_s) + l.toHtmlEscaped();
    return out;
}

QByteArray Notes::cleanPng(const QByteArray &png, int most)
{
    QBuffer in;
    in.setData(png);
    in.open(QIODevice::ReadOnly);
    QImageReader r(&in, "png");
    r.setDecideFormatFromContent(false);
    const QSize size = r.size();   // from the header, before anything is decoded
    if (!size.isValid() || size.width() > 1024 || size.height() > 1024)
        return {};
    QImage i;
    if (!r.read(&i) || i.isNull())
        return {};
    if (i.width() > most || i.height() > most)
        i = i.scaled(most, most, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    i.convertTo(QImage::Format_RGBA8888);
    const QImage bare(i.constBits(), i.width(), i.height(), i.bytesPerLine(), QImage::Format_RGBA8888);   // without its texts and profiles
    QByteArray out;
    QBuffer o(&out);
    o.open(QIODevice::WriteOnly);
    return bare.save(&o, "png") ? out : QByteArray();
}

void Notes::icon(const QString &pkg, const QString &png64)
{
    if (m_icons.size() >= kIcons && !m_icons.contains(pkg))
        return;
    const auto data = QByteArray::fromBase64Encoding(png64.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    const QByteArray png = data ? cleanPng(*data) : QByteArray();
    if (png.isEmpty() || !QDir().mkpath(m_folder) || !QFile::setPermissions(m_folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return;
    // named after the picture: whoever shows it may keep what it once read from a name
    const QString file = m_folder + u'/' + QString::fromLatin1(QCryptographicHash::hash(QByteArray(pkg.toUtf8() + png), QCryptographicHash::Sha256).first(16).toHex()) + u".png"_s;
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(png) != png.size())
        return;
    const QString old = m_icons.value(pkg);
    m_icons[pkg] = file;
    if (!old.isEmpty() && old != file)
        QFile::remove(old);
}

QString Notes::iconFile(const QString &pkg) const
{
    return m_icons.value(pkg);
}

void Notes::send(const QString &key, bool own, const QString &app, const QString &icon, const QString &title, const QString &body,
                 const QStringList &actions, const QVariantMap &hints, int timeout)
{
    auto call = QDBusMessage::createMethodCall(kService, kPath, kService, u"Notify"_s);
    call.setAutoStartService(false);
    call << app << m_shown.value(key).id << icon << title << body << actions << hints << timeout;
    const QDBusReply<uint> id = m_bus.call(call, QDBus::Block, 2000);
    if (!id.isValid() || id.value() == 0)
        return;
    m_shown[key] = {id.value(), own, false, ++m_count};
    if (m_shown.size() > kMost) {
        const auto oldest = std::min_element(m_shown.cbegin(), m_shown.cend(), [](const Shown &a, const Shown &b) { return a.nr < b.nr; });
        const uint old = oldest->id;
        m_shown.erase(oldest);
        close(old);
    }
}

void Notes::show(const QJsonObject &n)
{
    const QString key = n[u"key"].toString(), pkg = n[u"pkg"].toString(), app = phone::oneLine(n[u"app"].toString());
    if (key.isEmpty() || key.contains(u'\n'))
        return;
    m_banners = std::min(5.0, m_banners + m_refill.restart() / 2000.0);
    const bool banner = !n[u"old"].toBool() && m_banners >= 1;
    if (banner)
        m_banners -= 1;
    static const QStringList texts = {u"com.google.android.apps.messaging"_s, u"com.samsung.android.messaging"_s, u"com.android.mms"_s};
    QVariantMap hints{{u"desktop-entry"_s, u"org.shelf.phone"_s},   // one entry in Settings and in a Focus; which apps the phone has is written nowhere
                      {u"x-shelf-phone"_s, pkg}, {u"x-shelf-phone-name"_s, m_phone}, {u"x-shelf-phone-open"_s, texts.contains(pkg) ? u"messages"_s : u"phone"_s}};
    if (!banner)
        hints[u"x-shelf-center-only"_s] = true;
    if (n[u"quiet"].toBool())
        hints[u"suppress-sound"_s] = true;
    if (n[u"reply"].toBool())
        hints[u"x-kde-reply-placeholder-text"_s] = tr("Message");
    const QString title = phone::oneLine(n[u"title"].toString());
    send(key, false, app.isEmpty() ? tr("Phone") : app, m_icons.value(pkg, u"phone"_s), title, plain(n[u"text"].toString()),
         n[u"reply"].toBool() ? QStringList{u"inline-reply"_s, tr("Reply")} : QStringList(), hints, -1);
}

void Notes::tell(const QString &tag, const QString &title, const QString &text, const QStringList &actions, const QString &open, bool stays)
{
    QVariantMap hints{{u"desktop-entry"_s, u"org.shelf.phone"_s}};
    if (!open.isEmpty())
        hints[u"x-shelf-phone-open"_s] = open;
    send(u'\n' + tag, true, tr("Phone"), u"phone"_s, phone::oneLine(title), plain(text), actions, hints, stays ? 0 : -1);
}

void Notes::withdraw(const QString &tag)
{
    gone(u'\n' + tag);
}

void Notes::close(uint id)
{
    auto call = QDBusMessage::createMethodCall(kService, kPath, kService, u"CloseNotification"_s);
    call.setAutoStartService(false);
    call << id;
    m_bus.send(call);
}

void Notes::gone(const QString &key)
{
    if (const auto it = m_shown.constFind(key); it != m_shown.cend()) {
        const uint id = it->id;
        m_shown.erase(it);
        close(id);
    }
}

void Notes::clear()
{
    for (const Shown &s : std::as_const(m_shown))
        close(s.id);
    m_shown.clear();
    m_icons.clear();
    QDir(m_folder).removeRecursively();
}

QString Notes::keyOf(uint id) const
{
    for (auto it = m_shown.cbegin(); it != m_shown.cend(); ++it)
        if (it->id == id)
            return it.key();
    return {};
}

void Notes::onClosed(uint id, uint reason)
{
    const QString key = keyOf(id);
    if (key.isEmpty())
        return;
    const Shown s = m_shown.take(key);
    if (s.own) {
        if (!s.opened)
            Q_EMIT chosen(key.sliced(1), QString());
    } else if (reason == 2 && !s.opened) {   // by the user; a click that opened something leaves it on the phone
        Q_EMIT dismissed(key);
    }
}

void Notes::onAction(uint id, const QString &action)
{
    const QString key = keyOf(id);
    if (key.isEmpty())
        return;
    Shown &s = m_shown[key];
    s.opened = true;
    if (s.own)
        Q_EMIT chosen(key.sliced(1), action);
}

void Notes::onReplied(uint id, const QString &text)
{
    const QString key = keyOf(id);
    if (key.isEmpty() || m_shown[key].own || text.trimmed().isEmpty())
        return;
    m_shown[key].opened = true;   // the phone takes it away itself when the reply has gone out
    Q_EMIT replied(key, text);
}
