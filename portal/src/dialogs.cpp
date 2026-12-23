#include "dialogs.h"
#include "icons.h"

#include <KService>
#include <QDBusConnection>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMimeDatabase>
#include <QProcess>
#include <QUrl>
#include <pwd.h>
#include <unistd.h>

#include "portal.h"
#include "screenshot.h"

Q_LOGGING_CATEGORY(lcDialogs, "shelf.portal.dialogs", QtInfoMsg)

using namespace Qt::StringLiterals;

DialogRequest::DialogRequest(const QDBusMessage &call, const QDBusObjectPath &handle, Mapper mapper, QObject *parent)
    : QObject(parent)
    , m_call(call)
    , m_mapper(std::move(mapper))
{
    auto *req = new PortalRequest(handle, this);
    connect(req, &PortalRequest::closeRequested, this, [this] {
        finish(2, {});
        if (window)
            QMetaObject::invokeMethod(window, "close");
    });
}

void DialogRequest::finish(uint response, const QVariantMap &results)
{
    if (m_finished)
        return;
    m_finished = true;
    Q_EMIT finishedChanged();
    const QVariantMap mapped = response == 0 && m_mapper ? m_mapper(results) : QVariantMap{};
    const uint sent = forcedResponse >= 0 ? uint(forcedResponse) : response;
    qCInfo(lcDialogs) << "response" << sent << mapped.keys();
    if (replies)
        Portal::reply(m_call, sent, mapped);
    Q_EMIT done(response, mapped, results);
    deleteLater();
}

namespace Dialogs
{

static KService::Ptr serviceFor(const QString &appId)
{
    if (appId.isEmpty())
        return {};
    QString id = appId;
    if (id.endsWith(u".desktop"_s))
        id.chop(8);
    return KService::serviceByDesktopName(id);
}

QString appDisplayName(const QString &appId)
{
    if (const auto s = serviceFor(appId))
        return s->name();
    if (appId.isEmpty())
        return u"An app"_s;
    return appId.section(u'.', -1);
}

QString appIconName(const QString &appId)
{
    if (const auto s = serviceFor(appId))
        return ShelfKit::Icons::forApp(appId, s->icon());
    return appId.isEmpty() ? u"finder"_s : appId;
}

QVariantList appEntries(const QStringList &desktopIds)
{
    QVariantList out;
    for (const QString &id : desktopIds) {
        const auto s = serviceFor(id);
        out.append(QVariantMap{{u"id"_s, id},
                               {u"name"_s, s ? s->name() : id.section(u'.', -1)},
                               {u"icon"_s, ShelfKit::Icons::forApp(id, s ? s->icon() : QString())}});
    }
    return out;
}

QVariantMap appChooserProps(const QString &appId, const QStringList &choices, const QVariantMap &options)
{
    Q_UNUSED(appId)
    QVariantList apps = appEntries(choices);
    const QString last = options.value(u"last_choice"_s).toString();
    QString fileName = options.value(u"filename"_s).toString();
    if (fileName.isEmpty()) {
        const QUrl uri(options.value(u"uri"_s).toString());
        fileName = uri.isLocalFile() ? uri.fileName() : uri.host();
    }
    QString description;
    const QString type = options.value(u"content_type"_s).toString();
    if (!type.isEmpty()) {
        const QMimeType mt = QMimeDatabase().mimeTypeForName(type);
        if (mt.isValid())
            description = mt.comment();
    }
    return {{u"apps"_s, apps},
            {u"selectedId"_s, choices.contains(last) ? last : choices.value(0)},
            {u"fileName"_s, fileName},
            {u"contentDescription"_s, description}};
}

QVariantMap accessProps(const QString &appId, const QString &title, const QString &subtitle, const QString &body,
                        const QVariantMap &options)
{
    PortalTypes::registerTypes();
    QVariantList choices;
    if (options.contains(u"choices"_s)) {
        const auto list = PortalTypes::value<PortalChoiceList>(options.value(u"choices"_s));
        for (const PortalChoice &c : list) {
            QVariantList opts;
            QString value = c.options.isEmpty() ? (c.initial == u"true"_s ? u"true"_s : u"false"_s) : c.options.value(0).id;
            for (const PortalChoiceOption &o : c.options) {
                opts.append(QVariantMap{{u"id"_s, o.id}, {u"label"_s, o.label}});
                if (o.id == c.initial)
                    value = o.id;
            }
            choices.append(QVariantMap{{u"id"_s, c.id}, {u"label"_s, c.label}, {u"checkbox"_s, c.options.isEmpty()},
                                       {u"options"_s, opts}, {u"value"_s, value}});
        }
    }
    QString icon = options.value(u"icon"_s).toString();
    if (icon.isEmpty())
        icon = appIconName(appId);
    return {{u"accessTitle"_s, title},
            {u"subtitle"_s, subtitle},
            {u"bodyText"_s, body},
            {u"appName"_s, appDisplayName(appId)},
            {u"appIcon"_s, icon},
            {u"denyLabel"_s, options.value(u"deny_label"_s).toString()},
            {u"grantLabel"_s, options.value(u"grant_label"_s).toString()},
            {u"choices"_s, choices}};
}

QVariantMap accessResults(const QVariantMap &qmlResults)
{
    PortalTypes::registerTypes();
    PortalChoiceOptionList chosen;
    const QVariantList list = qmlResults.value(u"choices"_s).toList();
    for (const QVariant &v : list) {
        const QVariantList pair = v.toList();
        if (pair.size() == 2)
            chosen.append({pair.at(0).toString(), pair.at(1).toString()});
    }
    QVariantMap m;
    if (!chosen.isEmpty())
        m.insert(u"choices"_s, QVariant::fromValue(chosen));
    return m;
}

void install(QObject *root, PanelHost *host)
{
    new AppChooserPortal(root, host);
    new AccessPortal(root, host);
    new AccountPortal(root, host);
    new WallpaperPortal(root, host);
    new DynamicLauncherPortal(root, host);
    new ScreenshotPortal(root, host);
}

} // namespace Dialogs

// ---------------------------------------------------------------- AppChooser
AppChooserPortal::AppChooserPortal(QObject *parent, PanelHost *host)
    : QDBusAbstractAdaptor(parent)
    , m_host(host)
{
}

uint AppChooserPortal::ChooseApplication(const QDBusObjectPath &handle, const QString &app_id,
                                         const QString &parent_window, const QStringList &choices,
                                         const QVariantMap &options, const QDBusMessage &message, QVariantMap &results)
{
    Q_UNUSED(results)
    qCInfo(lcDialogs) << "ChooseApplication" << app_id << choices;
    message.setDelayedReply(true);
    auto *req = new DialogRequest(message, handle, [](const QVariantMap &r) {
        return QVariantMap{{u"choice"_s, r.value(u"choice"_s).toString()}};
    }, this);
    QVariantMap props = Dialogs::appChooserProps(app_id, choices, options);
    props.insert(u"request"_s, QVariant::fromValue<QObject *>(req));
    props.insert(u"appId"_s, app_id);
    req->window = m_host->showDialog(u"appchooser"_s, props, parent_window, options.value(u"modal"_s, true).toBool());
    if (!req->window)
        req->finish(2, {});
    else
        m_open.insert(handle.path(), req);
    return 2;
}

void AppChooserPortal::UpdateChoices(const QDBusObjectPath &handle, const QStringList &choices)
{
    const auto req = m_open.value(handle.path());
    if (req && req->window)
        req->window->setProperty("apps", Dialogs::appEntries(choices));
}

// ---------------------------------------------------------------- Access
AccessPortal::AccessPortal(QObject *parent, PanelHost *host)
    : QDBusAbstractAdaptor(parent)
    , m_host(host)
{
}

uint AccessPortal::AccessDialog(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window,
                                const QString &title, const QString &subtitle, const QString &body,
                                const QVariantMap &options, const QDBusMessage &message, QVariantMap &results)
{
    Q_UNUSED(results)
    qCInfo(lcDialogs) << "AccessDialog" << app_id << title;
    message.setDelayedReply(true);
    auto *req = new DialogRequest(message, handle, &Dialogs::accessResults, this);
    QVariantMap props = Dialogs::accessProps(app_id, title, subtitle, body, options);
    props.insert(u"request"_s, QVariant::fromValue<QObject *>(req));
    props.insert(u"appId"_s, app_id);
    req->window = m_host->showDialog(u"access"_s, props, parent_window, options.value(u"modal"_s, true).toBool());
    if (!req->window)
        req->finish(2, {});
    return 2;
}

// ---------------------------------------------------------------- Account
AccountPortal::AccountPortal(QObject *parent, PanelHost *host)
    : QDBusAbstractAdaptor(parent)
    , m_host(host)
{
}

static QVariantMap userInfo()
{
    const passwd *pw = getpwuid(getuid());
    const QString login = pw ? QString::fromLocal8Bit(pw->pw_name) : qEnvironmentVariable("USER");
    QString name = pw && pw->pw_gecos ? QString::fromLocal8Bit(pw->pw_gecos).section(u',', 0, 0) : QString();
    if (name.isEmpty())
        name = login;
    QString image;
    const QStringList candidates{QString(u"/var/lib/AccountsService/icons/"_s + login),
                                 QString(QDir::homePath() + u"/.face.icon"_s), QString(QDir::homePath() + u"/.face"_s)};
    for (const QString &p : candidates)
        if (QFileInfo(p).isReadable()) {
            image = QUrl::fromLocalFile(p).toString();
            break;
        }
    return {{u"id"_s, login}, {u"name"_s, name}, {u"image"_s, image}};
}

uint AccountPortal::GetUserInformation(const QDBusObjectPath &handle, const QString &app_id, const QString &window,
                                       const QVariantMap &options, const QDBusMessage &message, QVariantMap &results)
{
    Q_UNUSED(results)
    qCInfo(lcDialogs) << "GetUserInformation" << app_id << window;
    message.setDelayedReply(true);
    const QVariantMap info = userInfo();
    auto *req = new DialogRequest(message, handle, [info](const QVariantMap &) { return info; }, this);
    const QString appName = app_id.isEmpty() ? u"this app"_s : Dialogs::appDisplayName(app_id);
    QString body = u"%1 will see your name, \u201c%2\u201d, and your picture."_s.arg(app_id.isEmpty() ? u"The app"_s : appName,
                                                                                    info.value(u"name"_s).toString());
    const QString reason = options.value(u"reason"_s).toString();
    if (!reason.isEmpty())
        body = reason + u"\n\n"_s + body;
    const QVariantMap props{{u"request"_s, QVariant::fromValue<QObject *>(req)},
                            {u"appId"_s, app_id},
                            {u"accessTitle"_s, u"Share your name and picture with %1?"_s.arg(appName)},
                            {u"bodyText"_s, body},
                            {u"appIcon"_s, Dialogs::appIconName(app_id)},
                            {u"denyLabel"_s, u"Cancel"_s},
                            {u"grantLabel"_s, u"Share"_s}};
    req->window = m_host->showDialog(u"access"_s, props, window, true);
    if (!req->window)
        req->finish(2, {});
    return 2;
}

// ---------------------------------------------------------------- DynamicLauncher
DynamicLauncherPortal::DynamicLauncherPortal(QObject *parent, PanelHost *host)
    : QDBusAbstractAdaptor(parent)
    , m_host(host)
{
}

uint DynamicLauncherPortal::PrepareInstall(const QDBusObjectPath &handle, const QString &app_id,
                                           const QString &parent_window, const QString &name,
                                           const QDBusVariant &icon_v, const QVariantMap &options,
                                           const QDBusMessage &message, QVariantMap &results)
{
    Q_UNUSED(results)
    qCInfo(lcDialogs) << "PrepareInstall" << app_id << name;
    message.setDelayedReply(true);
    const QVariant icon = icon_v.variant();
    auto *req = new DialogRequest(message, handle, [name, icon](const QVariantMap &) {
        return QVariantMap{{u"name"_s, name}, {u"icon"_s, QVariant::fromValue(QDBusVariant(icon))}};
    }, this);
    const bool web = options.value(u"launcher_type"_s).toUInt() == 2;
    const QString appName = Dialogs::appDisplayName(app_id);
    const QString target = options.value(u"target"_s).toString();
    const QVariantMap props{{u"request"_s, QVariant::fromValue<QObject *>(req)},
                            {u"appId"_s, app_id},
                            {u"accessTitle"_s, u"Add \u201c%1\u201d to Applications?"_s.arg(name)},
                            {u"bodyText"_s, web && !target.isEmpty()
                                 ? u"%1 will add a web app for %2 to Applications and Launchpad."_s.arg(appName, QUrl(target).host())
                                 : u"%1 will add it to Applications and Launchpad."_s.arg(appName)},
                            {u"appIcon"_s, Dialogs::appIconName(app_id)},
                            {u"denyLabel"_s, u"Cancel"_s},
                            {u"grantLabel"_s, u"Add"_s}};
    req->window = m_host->showDialog(u"access"_s, props, parent_window, options.value(u"modal"_s, true).toBool());
    if (!req->window)
        req->finish(2, {});
    return 2;
}

// ---------------------------------------------------------------- Wallpaper
WallpaperPortal::WallpaperPortal(QObject *parent, PanelHost *host)
    : QDBusAbstractAdaptor(parent)
    , m_host(host)
{
}

uint WallpaperPortal::SetWallpaperURI(const QDBusObjectPath &handle, const QString &app_id,
                                      const QString &parent_window, const QString &uri, const QVariantMap &options,
                                      const QDBusMessage &message)
{
    Q_UNUSED(options)
    // Shelf's desktop pictures are the asset pack's sets (Settings > Wallpaper); a picture from an app can't be used
    // yet, so say so in a Shelf alert (KDE's backend would set Plasma's hidden wallpaper and show its own preview).
    message.setDelayedReply(true);
    auto *req = new DialogRequest(message, handle, nullptr, this);
    req->forcedResponse = 2;
    connect(req, &DialogRequest::done, this, [](uint response) {
        if (response == 0)
            QProcess::startDetached(u"shelf-settings"_s, {u"--pane"_s, u"wallpaper"_s});
    });
    const QString name = QUrl(uri).fileName();
    const QVariantMap props{{u"request"_s, QVariant::fromValue<QObject *>(req)},
                            {u"appId"_s, app_id},
                            {u"accessTitle"_s, u"Shelf can\u2019t use \u201c%1\u201d as the desktop picture"_s.arg(name.isEmpty() ? uri : name)},
                            {u"bodyText"_s, u"%1 asked to set a picture of its own. Choose a desktop picture in System Settings > Wallpaper."_s.arg(Dialogs::appDisplayName(app_id))},
                            {u"appIcon"_s, u"system-settings"_s},
                            {u"denyLabel"_s, u"OK"_s},
                            {u"grantLabel"_s, u"Open Settings"_s}};
    req->window = m_host->showDialog(u"access"_s, props, parent_window, true);
    if (!req->window)
        req->finish(2, {});
    return 2;
}
