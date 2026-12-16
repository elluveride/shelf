#include "panelhost.h"

#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

#include "docicon.h"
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
    m_engine->addImageProvider(u"docicon"_s, new DocIconProvider);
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
    window->show();
    window->raise();
    window->requestActivate();
}

void QmlPanelHost::showFilePanel(PanelRequest *request, const QString &parentWindow, bool modal)
{
    QVariant window;
    if (!m_root || !QMetaObject::invokeMethod(m_root, "filePanel", Q_RETURN_ARG(QVariant, window),
                                              Q_ARG(QVariant, QVariant::fromValue<QObject *>(request)))) {
        request->cancel();
        return;
    }
    present(window.value<QObject *>(), parentWindow, modal);
}

QObject *QmlPanelHost::showDialog(const QString &kind, const QVariantMap &props, const QString &parentWindow, bool modal)
{
    QVariant window;
    if (!m_root || !QMetaObject::invokeMethod(m_root, "dialog", Q_RETURN_ARG(QVariant, window), Q_ARG(QVariant, kind),
                                              Q_ARG(QVariant, props)))
        return nullptr;
    QObject *w = window.value<QObject *>();
    present(w, parentWindow, modal);
    return w;
}
