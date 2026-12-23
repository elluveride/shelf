#include "alerts.h"

using namespace Qt::StringLiterals;

Alerts *Alerts::instance()
{
    static auto *a = new Alerts(nullptr);
    return a;
}

Alerts *Alerts::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

void Alerts::ask(const QVariantMap &prompt, Reply reply)
{
    m_queue.append({prompt, std::move(reply)});
    if (m_queue.size() == 1)
        Q_EMIT currentChanged();
}

void Alerts::message(const QString &title, const QString &info, const QString &icon)
{
    ask({{u"title"_s, title}, {u"info"_s, info}, {u"icon"_s, icon},
         {u"buttons"_s, QVariantList{QVariantMap{{u"id"_s, u"ok"_s}, {u"text"_s, tr("OK")}, {u"default"_s, true}, {u"cancel"_s, true}}}}}, {});
}

void Alerts::answer(const QString &choice, bool applyToAll)
{
    if (m_queue.isEmpty())
        return;
    const Entry e = m_queue.takeFirst();   // before the reply, which may ask the next question
    if (e.reply)
        e.reply(choice, applyToAll);
    Q_EMIT currentChanged();
}

void Alerts::cancel()
{
    const QVariantList buttons = current().value(u"buttons"_s).toList();
    for (const QVariant &b : buttons)
        if (b.toMap().value(u"cancel"_s).toBool())
            return answer(b.toMap().value(u"id"_s).toString());
}
