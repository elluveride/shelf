#pragma once
#include <QObject>
#include <QPointer>

#include "portal.h"

class QQmlApplicationEngine;

// The real UI: one QML engine for the backend process (ShelfPortal module, PortalApp.qml root) creating one window
// per request, parented to the app's window (WindowParent) and drawn with Finder's views.
class QmlPanelHost : public QObject, public PanelHost
{
    Q_OBJECT
public:
    explicit QmlPanelHost(QObject *parent = nullptr);
    ~QmlPanelHost() override;
    bool load();
    void showFilePanel(PanelRequest *request, const QString &parentWindow, bool modal) override;
    QObject *showDialog(const QString &kind, const QVariantMap &props, const QString &parentWindow, bool modal) override;

private:
    void present(QObject *window, const QString &parentWindow, bool modal);
    QQmlApplicationEngine *m_engine = nullptr;
    QPointer<QObject> m_root;
};
