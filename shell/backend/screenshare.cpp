#include "screenshare.h"

#include <QGuiApplication>
#include <QScreen>
#include <QTimer>

#include <pipewire/pipewire.h>

using namespace Qt::StringLiterals;

// Its own thread; everything it hears is handed to the main thread
struct ScreenShare::Link {
    ScreenShare *q;
    pw_thread_loop *loop = nullptr;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    pw_registry *registry = nullptr;
    spa_hook coreHook{}, registryHook{};

    explicit Link(ScreenShare *share) : q(share)
    {
        pw_init(nullptr, nullptr);
        loop = pw_thread_loop_new("shelf-share", nullptr);
        context = loop ? pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0) : nullptr;
        if (!context || pw_thread_loop_start(loop) != 0)
            return;
        pw_thread_loop_lock(loop);
        core = pw_context_connect(context, nullptr, 0);
        if (core) {
            static const pw_core_events events = [] {
                pw_core_events e{};
                e.version = PW_VERSION_CORE_EVENTS;
                e.error = [](void *o, uint32_t id, int, int res, const char *) {
                    if (id == PW_ID_CORE && res == -EPIPE)   // the sound server was restarted
                        QMetaObject::invokeMethod(static_cast<Link *>(o)->q, [q = static_cast<Link *>(o)->q] { q->connectSoon(2000); }, Qt::QueuedConnection);
                };
                return e;
            }();
            pw_core_add_listener(core, &coreHook, &events, this);
            registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
            static const pw_registry_events heard = [] {
                pw_registry_events e{};
                e.version = PW_VERSION_REGISTRY_EVENTS;
                e.global = [](void *o, uint32_t id, uint32_t, const char *type, uint32_t, const spa_dict *props) {
                    const char *name = props && !strcmp(type, PW_TYPE_INTERFACE_Node) ? spa_dict_lookup(props, PW_KEY_NODE_NAME) : nullptr;
                    if (name && isScreencast(QString::fromUtf8(name), QString::fromUtf8(spa_dict_lookup(props, PW_KEY_MEDIA_CLASS))))
                        QMetaObject::invokeMethod(static_cast<Link *>(o)->q, [q = static_cast<Link *>(o)->q, id, n = QString::fromUtf8(name)] { q->node(id, n); }, Qt::QueuedConnection);
                };
                e.global_remove = [](void *o, uint32_t id) {
                    QMetaObject::invokeMethod(static_cast<Link *>(o)->q, [q = static_cast<Link *>(o)->q, id] { q->node(id, {}); }, Qt::QueuedConnection);
                };
                return e;
            }();
            pw_registry_add_listener(registry, &registryHook, &heard, this);
        }
        pw_thread_loop_unlock(loop);
    }

    ~Link()
    {
        if (loop) {
            pw_thread_loop_lock(loop);
            if (registry)
                pw_proxy_destroy(reinterpret_cast<pw_proxy *>(registry));
            if (core)
                pw_core_disconnect(core);
            pw_thread_loop_unlock(loop);
            pw_thread_loop_stop(loop);
            if (context)
                pw_context_destroy(context);
            pw_thread_loop_destroy(loop);
        }
    }
};

ScreenShare::ScreenShare(QObject *parent) : QObject(parent)
{
    const auto follow = [this](QScreen *s) { connect(s, &QScreen::geometryChanged, this, &ScreenShare::look); };
    for (QScreen *s : QGuiApplication::screens())
        follow(s);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this, follow](QScreen *s) { follow(s); look(); });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &ScreenShare::look, Qt::QueuedConnection);
}

ScreenShare::~ScreenShare() = default;

bool ScreenShare::isScreencast(const QString &nodeName, const QString &mediaClass) { return nodeName.startsWith(u"kwin"_s) && mediaClass == u"Stream/Output/Video"; }

bool ScreenShare::mirrored(const QList<QRect> &screens)
{
    for (qsizetype i = 0; i < screens.size(); ++i)
        for (qsizetype j = i + 1; j < screens.size(); ++j)
            if (screens.at(i).intersects(screens.at(j)))
                return true;
    return false;
}

void ScreenShare::setWatching(bool on)
{
    if (on == m_watching)
        return;
    m_watching = on;
    m_casts.clear();
    m_link.reset();
    if (on)
        m_link = std::make_unique<Link>(this);
    look();
}

void ScreenShare::connectSoon(int ms)
{
    m_casts.clear();   // their server is gone, and they with it
    look();
    QTimer::singleShot(ms, this, [this] {
        if (!m_watching)
            return;
        m_link.reset();
        m_link = std::make_unique<Link>(this);
        if (!m_link->core)
            connectSoon(10000);
    });
}

void ScreenShare::node(uint id, const QString &name)
{
    if (!m_watching || (name.isEmpty() && !m_casts.contains(id)))
        return;
    if (name.isEmpty())
        m_casts.remove(id);
    else
        m_casts.insert(id, name);
    look();
}

void ScreenShare::look()
{
    QList<QRect> at;
    for (const QScreen *s : QGuiApplication::screens())
        at << s->geometry();
    const bool now = m_watching && (!m_casts.isEmpty() || mirrored(at));
    if (now == m_active)
        return;
    m_active = now;
    Q_EMIT activeChanged(now);
}
