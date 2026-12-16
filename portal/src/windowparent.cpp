#include "windowparent.h"

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QPointer>
#include <QWindow>
#include <QtWaylandClient/QWaylandClientExtension>
#include <qpa/qplatformwindow_p.h>

#include "qwayland-xdg-dialog-v1.h"
#include "qwayland-xdg-foreign-unstable-v2.h"

Q_LOGGING_CATEGORY(lcParent, "shelf.portal.parent", QtInfoMsg)

using namespace Qt::StringLiterals;

namespace
{

class Importer : public QWaylandClientExtensionTemplate<Importer>, public QtWayland::zxdg_importer_v2
{
public:
    Importer()
        : QWaylandClientExtensionTemplate<Importer>(1)
    {
        initialize();
    }
};

class DialogManager : public QWaylandClientExtensionTemplate<DialogManager>, public QtWayland::xdg_wm_dialog_v1
{
public:
    DialogManager()
        : QWaylandClientExtensionTemplate<DialogManager>(1)
    {
        initialize();
    }
};

Importer *importer()
{
    static Importer *i = QGuiApplication::platformName().startsWith(u"wayland") ? new Importer : nullptr;
    return i;
}

DialogManager *dialogs()
{
    static DialogManager *d = QGuiApplication::platformName().startsWith(u"wayland") ? new DialogManager : nullptr;
    return d;
}

// Lives as long as the window: the imported handle and the dialog object.
class Attachment : public QObject
{
public:
    Attachment(QWindow *w, const QString &handle, bool modal)
        : QObject(w)
        , m_window(w)
        , m_handle(handle)
        , m_modal(modal)
    {
    }
    ~Attachment() override { release(); }

    void apply()
    {
        auto *wl = m_window ? m_window->nativeInterface<QNativeInterface::Private::QWaylandWindow>() : nullptr;
        if (!wl || !wl->surface())
            return;
        auto *toplevel = wl->surfaceRole<::xdg_toplevel>();
        if (!toplevel)
            return;
        release();
        if (!m_handle.isEmpty() && importer() && importer()->isActive()) {
            m_imported = importer()->import_toplevel(m_handle);
            zxdg_imported_v2_set_parent_of(m_imported, wl->surface());
            qCInfo(lcParent) << "parented to" << m_handle;
        }
        if (m_modal && dialogs() && dialogs()->isActive()) {
            m_dialog = dialogs()->get_xdg_dialog(toplevel);
            xdg_dialog_v1_set_modal(m_dialog);
        }
    }

private:
    void release()
    {
        if (m_dialog)
            xdg_dialog_v1_destroy(std::exchange(m_dialog, nullptr));
        if (m_imported)
            zxdg_imported_v2_destroy(std::exchange(m_imported, nullptr));
    }
    QPointer<QWindow> m_window;
    QString m_handle;
    bool m_modal;
    ::zxdg_imported_v2 *m_imported = nullptr;
    ::xdg_dialog_v1 *m_dialog = nullptr;
};

} // namespace

namespace WindowParent
{

void attach(QWindow *window, const QString &parentHandle, bool modal)
{
    if (!window)
        return;
    const auto [kind, handle] = parse(parentHandle);
    if (kind == u"x11"_s)
        qCInfo(lcParent) << "X11 parent" << handle << "can't parent a Wayland dialog; centring instead";
    if (!importer())
        return;   // offscreen tests, X11 platform
    auto *att = new Attachment(window, kind == u"wayland"_s ? handle : QString(), modal);
    window->create();
    auto *wl = window->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
    if (!wl)
        return;
    QObject::connect(wl, &QNativeInterface::Private::QWaylandWindow::surfaceRoleCreated, att, [att] { att->apply(); });
    // the globals may still be binding when the first request arrives
    QObject::connect(importer(), &Importer::activeChanged, att, [att] { att->apply(); });
    att->apply();
}

} // namespace WindowParent
