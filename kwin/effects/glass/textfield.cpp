#include "textfield.h"

#include "input.h"
#include "wayland/seat.h"
#include "wayland/textinput_v2.h"
#include "wayland/textinput_v3.h"
#include "wayland_server.h"
#include "window.h"

#include <QDBusConnection>

namespace KWin
{

TextField::TextField(QObject *parent) : QObject(parent)
{
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/ShelfTextField"), this, QDBusConnection::ExportAllSlots);
}

TextField::~TextField() { QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/ShelfTextField")); }

QVariantMap TextField::Focused() const
{
    const auto numbers = [](const QRectF &r) { return QVariant::fromValue(QList<double>{r.x(), r.y(), r.width(), r.height()}); };
    const QPointF p = input()->globalPointer();
    QVariantMap out{{QStringLiteral("pointer"), numbers(QRectF(p, QSizeF(1, 1)))}};
    const SeatInterface *seat = waylandServer()->seat();
    Window *window = waylandServer()->findWindow(seat->focusedTextInputSurface());
    if (!window)
        return out;
    const auto field = [&](const auto *t) {
        if (!t || !t->isEnabled())
            return false;
        const RectF r = t->cursorRectangle();
        if (r.height() > 0)
            out.insert(QStringLiteral("caret"), numbers(QRectF(r.x(), r.y(), r.width(), r.height()).translated(window->bufferGeometry().topLeft())));
        out.insert(QStringLiteral("secret"), t->contentPurpose() == TextInputContentPurpose::Password || t->contentPurpose() == TextInputContentPurpose::Pin
                       || t->contentHints().testAnyFlags(TextInputContentHints(TextInputContentHint::HiddenText) | TextInputContentHint::SensitiveData));
        return true;
    };
    if (!field(seat->textInputV3()))
        field(seat->textInputV2());
    return out;
}
}
