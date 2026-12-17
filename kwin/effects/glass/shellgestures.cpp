#include "shellgestures.h"
#include "glass.h"

#include "effect/effecthandler.h"

#include <QAction>

namespace KWin
{

ShellGestures::ShellGestures(GlassDBus *dbus, QObject *parent)
    : QObject(parent)
    , m_dbus(dbus)
    , m_pinchDone(std::make_unique<QAction>())
    , m_spreadDone(std::make_unique<QAction>())
{
    // KWin triggers the action on release AND on cancel; the shell decides the outcome from the last progress and
    // the release velocity (like Mission Control's swipes).
    effects->registerTouchpadPinchShortcut(PinchDirection::Contracting, 4, m_pinchDone.get(), [this](qreal p) {
        m_pinch = p;
        Q_EMIT m_dbus->ShellGesture(QStringLiteral("apps-pinch"), p, false);
    });
    connect(m_pinchDone.get(), &QAction::triggered, this, [this] {
        Q_EMIT m_dbus->ShellGesture(QStringLiteral("apps-pinch"), m_pinch, true);
        m_pinch = 0;
    });
    effects->registerTouchpadPinchShortcut(PinchDirection::Expanding, 4, m_spreadDone.get(), [this](qreal p) {
        m_spread = p;
        Q_EMIT m_dbus->ShellGesture(QStringLiteral("spread"), p, false);
    });
    connect(m_spreadDone.get(), &QAction::triggered, this, [this] {
        Q_EMIT m_dbus->ShellGesture(QStringLiteral("spread"), m_spread, true);
        m_spread = 0;
    });
}

ShellGestures::~ShellGestures() = default;
}
