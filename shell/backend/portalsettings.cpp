#include "portalsettings.h"

#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QFile>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

static const QString kGroup = u"org.gnome.desktop.wm.preferences"_s;

static QString gtk4File()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/gtk-4.0/settings.ini"_s;
}

PortalSettings::PortalSettings(QObject *parent)
    : QDBusAbstractAdaptor(parent)
{
    qRegisterMetaType<PortalSettingsMap>("PortalSettingsMap");   // by the name in the slot; without it D-Bus refuses ReadAll
    qDBusRegisterMetaType<PortalSettingsMap>();
}

bool PortalSettings::publish(QObject *parent, QDBusConnection bus)
{
    auto *root = new QObject(parent);
    new PortalSettings(root);
    return bus.registerObject(u"/org/freedesktop/portal/desktop"_s, root, QDBusConnection::ExportAdaptors)
        && bus.registerService(u"org.freedesktop.impl.portal.desktop.shelfsettings"_s);
}

PortalSettingsMap PortalSettings::settings(const QStringList &namespaces, const QString &file)
{
    const bool asked = namespaces.isEmpty() || std::any_of(namespaces.begin(), namespaces.end(), [](const QString &n) {
        return n.isEmpty() || n == kGroup || (n.endsWith(u".*") && kGroup.startsWith(QStringView(n).chopped(1)));
    });
    QFile f(file);
    if (!asked || !f.open(QIODevice::ReadOnly))
        return {};
    bool inside = false;
    QString layout;
    while (!f.atEnd()) {   // a GKeyFile: QSettings would split the value at its commas
        const QString line = QString::fromUtf8(f.readLine(4096)).trimmed();
        if (line.startsWith(u'['))
            inside = line == u"[Settings]";
        else if (const qsizetype eq = line.indexOf(u'='); inside && eq > 0 && QStringView(line).first(eq).trimmed() == u"gtk-decoration-layout")
            layout = line.sliced(eq + 1).trimmed();
    }
    if (layout.isEmpty())
        return {};
    return {{kGroup, {{u"button-layout"_s, layout}}}};
}

void PortalSettings::ReadAll(const QStringList &namespaces, const QDBusMessage &, PortalSettingsMap &value)
{
    value = settings(namespaces, gtk4File());
}

void PortalSettings::Read(const QString &group, const QString &key, const QDBusMessage &message, QDBusVariant &value)
{
    const QVariant v = settings({group}, gtk4File()).value(group).value(key);
    if (v.isValid()) {
        value = QDBusVariant(v);
        return;
    }
    message.setDelayedReply(true);
    QDBusConnection::sessionBus().send(message.createErrorReply(u"org.freedesktop.portal.Error.NotFound"_s, u"Requested setting not found"_s));
}
