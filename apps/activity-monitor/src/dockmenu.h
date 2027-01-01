// The app's own part of its Dock tile's menu, as on macOS: Monitors and Dock Icon. It goes to the Dock as Shelf's key "shelf-menu" in the
// signal for badges (shell/backend/launcherentries.h), and the Dock calls Activate with the id of what was chosen.
#pragma once

#include <QJsonArray>
#include <QObject>

#include <functional>

class QAction;

namespace am {

class DockMenu : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.DockMenu")
public:
    struct Group { QString text; QList<QAction *> actions; };   // separators too
    DockMenu(const QList<Group> &groups, QObject *parent);
    QJsonArray items() const;
    void send() const;   // once more when a tick has changed

public Q_SLOTS:
    Q_SCRIPTABLE void Activate(const QString &id);

private:
    QList<Group> m_groups;
};

} // namespace am
