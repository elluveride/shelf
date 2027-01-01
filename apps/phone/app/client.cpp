#include "client.h"
#include "fileurls.h"
#include "firewall.h"
#include "identity.h"
#include "protocol.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>

using namespace Qt::StringLiterals;

static const QString kService = u"org.shelf.Phone1"_s, kPath = u"/Phone"_s;

static QVariantMap parsed(const QString &json)
{
    return QJsonDocument::fromJson(json.toUtf8()).object().toVariantMap();
}

PhoneClient *PhoneClient::instance()
{
    static auto *one = new PhoneClient(qApp);
    return one;
}

PhoneClient *PhoneClient::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

PhoneClient::PhoneClient(QObject *parent)
    : QObject(parent), m_on(QFile::exists(Identity::onFile()))
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kService, kPath, kService, u"Changed"_s, this, SLOT(onChanged()));
    bus.connect(kService, kPath, kService, u"PairingChanged"_s, this, SLOT(onPairing()));
    bus.connect(kService, kPath, kService, u"TransfersChanged"_s, this, SLOT(onTransfers()));
    bus.connect(kService, kPath, kService, u"TextsChanged"_s, this, SIGNAL(textsChanged(QString)));
    auto *watch = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watch, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &now) {
        m_running = !now.isEmpty();
        if (m_running) {
            m_patience.stop();
            m_failed = false;
            onChanged();
            onPairing();
            onTransfers();
        } else {
            m_state.clear();
            m_pairing.clear();
            m_transfers.clear();
            Q_EMIT pairingChanged();
            Q_EMIT transfersChanged();
        }
        Q_EMIT changed();
        Q_EMIT textsChanged(QString());
    });
    m_tick.setInterval(1000);   // the seconds left
    connect(&m_tick, &QTimer::timeout, this, &PhoneClient::onPairing);
    m_patience.setSingleShot(true);
    m_patience.setInterval(6000);
    connect(&m_patience, &QTimer::timeout, this, [this] { m_failed = m_on && !m_running; Q_EMIT changed(); });
    m_running = bus.isConnected() && bus.interface()->isServiceRegistered(kService);
    if (m_running) {
        onChanged();
        onPairing();
        onTransfers();
    } else if (m_on) {
        start();
    }
}

void PhoneClient::call(const QString &method, const QVariantList &arguments, std::function<void(const QString &, const QString &)> then)
{
    auto m = QDBusMessage::createMethodCall(kService, kPath, kService, method);
    m.setAutoStartService(false);
    m.setArguments(arguments);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 30000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, then] {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        const bool ok = r.type() == QDBusMessage::ReplyMessage;
        if (then)
            then(ok && !r.arguments().isEmpty() ? r.arguments().constFirst().toString() : QString(),
                 ok ? QString() : r.errorName() == u"org.shelf.Phone1.Error" && !r.errorMessage().isEmpty() ? r.errorMessage()
                 : r.errorName() == u"org.freedesktop.DBus.Error.AccessDenied" ? u"denied"_s : u"gone"_s);
    });
}

void PhoneClient::onChanged()
{
    call(u"State"_s, {}, [this](const QString &answer, const QString &why) {
        if (why.isEmpty()) {
            m_state = parsed(answer);
            m_firewall = m_state.value(u"paired"_s).toBool() ? QString() : firewall::on();
            m_firewallCommand = firewall::command(m_firewall, m_state.value(u"networks"_s).toStringList(), phone::limits().port);
            Q_EMIT changed();
        }
    });
}

void PhoneClient::copy(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

void PhoneClient::onPairing()
{
    call(u"Pairing"_s, {}, [this](const QString &answer, const QString &why) {
        if (m_denied != (why == u"denied")) {
            m_denied = !m_denied;
            Q_EMIT changed();
        }
        if (!why.isEmpty())
            return;
        const QVariantMap now = parsed(answer);
        now.isEmpty() ? m_tick.stop() : m_tick.isActive() ? void() : m_tick.start();
        if (now != m_pairing) {
            m_pairing = now;
            Q_EMIT pairingChanged();
        }
    });
}

void PhoneClient::onTransfers()
{
    call(u"Transfers"_s, {}, [this](const QString &answer, const QString &why) {
        if (!why.isEmpty())
            return;
        m_transfers = parsed(answer).value(u"list"_s).toList();
        Q_EMIT transfersChanged();
    });
}

void PhoneClient::turn(bool on)
{
    const QString file = Identity::onFile();
    if (on) {
        QDir().mkpath(QFileInfo(file).path());
        QFile f(file);
        if (!f.open(QIODevice::WriteOnly)) {
            Q_EMIT complained(tr("Shelf couldn't save that Phone is on."));
            return;
        }
        f.close();
        m_on = true;
        start();
    } else {
        QFile::remove(file);
        m_on = m_failed = false;
        m_patience.stop();
        call(u"Quit"_s);
    }
    Q_EMIT changed();
}

void PhoneClient::start()
{
    m_patience.start();
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered(u"org.freedesktop.systemd1"_s)) {
        auto m = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s, u"org.freedesktop.systemd1.Manager"_s, u"StartUnit"_s);
        m << u"shelf-phone.service"_s << u"replace"_s;
        bus.asyncCall(m);
        return;
    }
    // a session without systemd (the test sessions): the program itself
    const QString here = QCoreApplication::applicationDirPath();
    for (const QString &p : {here + u"/../lib/shelf-phone-link"_s, here + u"/shelf-phone-link"_s})
        if (QFileInfo(p).isExecutable()) {
            QProcess::startDetached(QFileInfo(p).canonicalFilePath(), {});
            return;
        }
}

bool PhoneClient::can(const QString &what) const
{
    if (!m_state.value(u"connected"_s).toBool() || !m_state.value(u"can"_s).toStringList().contains(what))
        return false;
    const QVariantMap on = m_state.value(u"on"_s).toMap();
    const QString feature = what.startsWith(u"sms.") ? u"messages"_s : what;
    return !on.contains(feature) || on.value(feature).toBool();
}

QStringList PhoneClient::able() const
{
    QStringList out = m_state.value(u"can"_s).toStringList();
    out.removeIf([this](const QString &what) { return !can(what); });
    return out;
}

void PhoneClient::send(const QList<QUrl> &urls)
{
    QStringList files;
    for (const QUrl &u : urls) {
        if (u.isLocalFile())
            files << u.toLocalFile();
        else if (urls.size() == 1)
            call(u"SendPage"_s, {QString::fromLatin1(u.toEncoded()), QString()}, [this](const QString &, const QString &why) {
                if (!why.isEmpty())
                    Q_EMIT complained(tr("This address can't be opened on the phone."));
            });
    }
    if (files.isEmpty())
        return;
    call(u"SendFiles"_s, {files}, [this](const QString &, const QString &why) {
        if (why.isEmpty())
            return;
        Q_EMIT complained(why == u"folder" ? tr("Folders can't be sent. Compress them first.") : why == u"many" ? tr("Send at most 100 files at a time.")
                          : why == u"busy" ? tr("Other files are still waiting. Try again when they are through.") : why == u"unreadable" ? tr("One of these files can't be read.")
                          : why == u"off" ? tr("Sending files is switched off, here or on the phone.") : tr("The phone isn't connected."));
    });
}

void PhoneClient::sendDropped(const QList<QUrl> &urls, const QString &own)
{
    send(QUrl::fromStringList(FileUrls::dropped(urls, own)));
}

void PhoneClient::scan()
{
    call(u"Scan"_s, {}, [this](const QString &, const QString &why) {
        if (!why.isEmpty())
            Q_EMIT complained(tr("The phone didn't open its scanner."));
    });
}

void PhoneClient::openMessages()
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {u"--messages"_s});
}

void PhoneClient::openPhone()
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
}

void PhoneClient::openScreen()
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {u"--screen"_s});
}

void PhoneClient::openCamera()
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {u"--camera"_s});
}

QString PhoneClient::size(double bytes)
{
    return QLocale().formattedDataSize(qint64(bytes), 1, QLocale::DataSizeSIFormat);
}
