#pragma once
#include <QList>
#include <QString>
#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-fake-input.h"

// Sends key chords to the focused window through KWin's org_kde_kwin_fake_input, for the menu bar's fallback menus
// (IDEA.md 5.1): apps without an exported DBusMenu (Electron, QML apps) get File > New Window, Edit > Copy,
// Settings… as the shortcut those items name. Events enter KWin after keyd, so "ctrl+c" arrives as Ctrl+C.
class KeySender : public QWaylandClientExtensionTemplate<KeySender>, public QtWayland::org_kde_kwin_fake_input
{
    Q_OBJECT
public:
    explicit KeySender(QObject *parent = nullptr);
    ~KeySender() override;

    // Press the chord's keys in order, release them in reverse. False when KWin doesn't offer fake input v4+.
    bool send(const QString &chord);
};
