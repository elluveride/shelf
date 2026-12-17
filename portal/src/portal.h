#pragma once
#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>
#include <functional>

class PanelRequest;
class QWindow;

// The UI side of the portal, behind an interface so tests can answer requests without windows.
class PanelHost
{
public:
    virtual ~PanelHost() = default;
    // Shows an Open/Save panel for the request (ends with request->done()).
    virtual void showFilePanel(PanelRequest *request, const QString &parentWindow, bool modal) = 0;
    // Generic dialogs (AppChooser, Access, Account, ...): `kind` names a QML component in PortalApp.qml, `props`
    // become its properties; the QML calls finish(response, results) on the returned object.
    virtual QObject *showDialog(const QString &kind, const QVariantMap &props, const QString &parentWindow, bool modal) = 0;
};

// org.freedesktop.impl.portal.Request at the request's handle path: the frontend calls Close() when the app gives
// up (or exits) while our dialog is open.
class PortalRequest : public QObject
{
    Q_OBJECT
public:
    PortalRequest(const QDBusObjectPath &handle, QObject *parent);
    ~PortalRequest() override;
    bool registered() const { return m_registered; }
Q_SIGNALS:
    void closeRequested();

private:
    QString m_path;
    bool m_registered = false;
};

class PortalRequestAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    explicit PortalRequestAdaptor(PortalRequest *parent)
        : QDBusAbstractAdaptor(parent)
        , m_request(parent)
    {
    }
public Q_SLOTS:
    void Close() { Q_EMIT m_request->closeRequested(); }

private:
    PortalRequest *m_request;
};

namespace Portal
{
// Sends (u response, a{sv} results) as the delayed reply of `call` (pairs with message.setDelayedReply(true)).
void reply(const QDBusMessage &call, uint response, const QVariantMap &results);
}
