#include "dockmenu.h"

#include <QAction>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace am {

DockMenu::DockMenu(const QList<Group> &groups, QObject *parent)
    : QObject(parent)
    , m_groups(groups)
{
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject(u"/org/shelf/DockMenu"_s, this, QDBusConnection::ExportScriptableSlots);
    auto *shell = new QDBusServiceWatcher(u"com.canonical.Unity"_s, bus, QDBusServiceWatcher::WatchForRegistration, this);   // the Dock, started later or anew
    connect(shell, &QDBusServiceWatcher::serviceRegistered, this, &DockMenu::send);
}

QJsonArray DockMenu::items() const
{
    QJsonArray out;
    for (qsizetype g = 0; g < m_groups.size(); ++g) {
        QJsonArray children;
        for (qsizetype i = 0; i < m_groups[g].actions.size(); ++i) {
            const QAction *a = m_groups[g].actions[i];
            if (a->isSeparator())
                children << QJsonObject{{u"separator"_s, true}};
            else
                children << QJsonObject{{u"text"_s, a->text()}, {u"id"_s, u"%1.%2"_s.arg(g).arg(i)}, {u"checked"_s, a->isChecked()}, {u"disabled"_s, !a->isEnabled()}};
        }
        out << QJsonObject{{u"text"_s, m_groups[g].text}, {u"children"_s, children}};
    }
    return out;
}

void DockMenu::send() const
{
    auto update = QDBusMessage::createSignal(u"/org/shelf/activitymonitor"_s, u"com.canonical.Unity.LauncherEntry"_s, u"Update"_s);
    update << u"application://org.shelf.activitymonitor.desktop"_s
           << QVariantMap{{u"shelf-menu"_s, QString::fromUtf8(QJsonDocument(items()).toJson(QJsonDocument::Compact))}};
    QDBusConnection::sessionBus().send(update);
}

void DockMenu::Activate(const QString &id)
{
    const int g = id.section(u'.', 0, 0).toInt(), i = id.section(u'.', 1, 1).toInt();
    if (g >= 0 && g < m_groups.size() && i >= 0 && i < m_groups[g].actions.size())
        m_groups[g].actions[i]->trigger();
}

} // namespace am
