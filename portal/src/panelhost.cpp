#include "panelhost.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

#include "heap.h"
#include "panelrequest.h"
#include "providers.h"
#include "thumbnails.h"
#include "windowparent.h"
#include "windowshadow.h"

using namespace Qt::StringLiterals;

QmlPanelHost::QmlPanelHost(QObject *parent)
    : QObject(parent)
{
}

QmlPanelHost::~QmlPanelHost()
{
    delete m_engine;
}

bool QmlPanelHost::load()
{
    ThumbnailManager::instance();   // on the GUI thread, before the image reader thread asks for it
    m_engine = new QQmlApplicationEngine;
    ShelfKit::registerImageProviders(m_engine);
    m_engine->addImageProvider(u"thumb"_s, new ThumbnailProvider);
    m_engine->loadFromModule(u"ShelfPortal"_s, u"PortalApp"_s);
    if (m_engine->rootObjects().isEmpty())
        return false;
    m_root = m_engine->rootObjects().constFirst();
    return true;
}

void QmlPanelHost::present(QObject *object, const QString &parentWindow, bool modal)
{
    auto *window = qobject_cast<QQuickWindow *>(object);
    if (!window)
        return;
    WindowParent::attach(window, parentWindow, modal);
    new ShelfWindowShadow(window);
    ShelfKit::Heap::trimAfter(window);
    window->show();
    window->raise();
    window->requestActivate();
}

// The panel belongs to the app that asked: with its app id (xdg_toplevel.set_app_id is sent when the window is
// created) the Dock and the menu bar treat the panel as that app's window instead of a separate "Portal" app.
static void adoptAppId(const QString &appId)
{
    QGuiApplication::setDesktopFileName(appId.isEmpty() ? u"org.shelf.portal"_s : appId);
}

void QmlPanelHost::showFilePanel(PanelRequest *request, const QString &parentWindow, bool modal)
{
    adoptAppId(request->appId());
    QVariant window;
    if (!m_root || !QMetaObject::invokeMethod(m_root, "filePanel", Q_RETURN_ARG(QVariant, window),
                                              Q_ARG(QVariant, QVariant::fromValue<QObject *>(request)))) {
        request->cancel();
        return;
    }
    if (QObject *w = window.value<QObject *>()) {
        request->setProperty("_shelfPanel", true);
        connect(w, &QObject::destroyed, request, &QObject::deleteLater);
    }
    present(window.value<QObject *>(), parentWindow, modal);
}

QObject *QmlPanelHost::showDialog(const QString &kind, const QVariantMap &props, const QString &parentWindow, bool modal)
{
    adoptAppId(props.value(u"appId"_s).toString());
    QVariant window;
    if (!m_root || !QMetaObject::invokeMethod(m_root, "dialog", Q_RETURN_ARG(QVariant, window), Q_ARG(QVariant, kind),
                                              Q_ARG(QVariant, props)))
        return nullptr;
    QObject *w = window.value<QObject *>();
    present(w, parentWindow, modal);
    return w;
}
