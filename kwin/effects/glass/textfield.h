#pragma once
// Where the text cursor of the focused app is, for the shell's Emoji & Symbols viewer: a Wayland client only knows its own
// windows. Apps tell KWin through text-input (Qt, GTK; not XWayland). Nothing of the text itself is passed on.
#include <QDBusContext>
#include <QObject>
#include <QVariantMap>

namespace KWin
{
class TextField : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.shelf.TextField")
public:
    explicit TextField(QObject *parent);   // on D-Bus as org.kde.KWin /ShelfTextField
    ~TextField() override;

public Q_SLOTS:
    // caret, pointer: [x, y, width, height] in global coordinates (caret only if a field is focused); secret: a password
    QVariantMap Focused() const;
};
}
