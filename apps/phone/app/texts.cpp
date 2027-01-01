#include "texts.h"
#include "client.h"
#include "protocol.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QUuid>

#include <algorithm>

using namespace Qt::StringLiterals;

Texts::Texts(QObject *parent)
    : QObject(parent)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(150);
    connect(&m_soon, &QTimer::timeout, this, &Texts::reload);
    auto *phone = PhoneClient::instance();
    connect(phone, &PhoneClient::textsChanged, this, [this] { m_soon.start(); });
    connect(phone, &PhoneClient::changed, this, [this, was = false]() mutable {
        const bool now = PhoneClient::instance()->can(u"sms.read"_s);
        if (now != was || !now)
            m_soon.start();
        was = now;
    });
    m_soon.start();
}

QString Texts::initials(const QString &name)
{
    QString out;
    for (const QString &word : name.split(u' ', Qt::SkipEmptyParts))
        if (word.at(0).isLetter() && out.size() < 2)
            out += word.at(0).toUpper();
    return out;
}

static QString when(qint64 ms, bool list)
{
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(ms);
    const qint64 days = t.date().daysTo(QDate::currentDate());
    const QLocale l;
    const QString clock = l.toString(t.time(), QLocale::ShortFormat);
    const QString day = days == 0 ? Texts::tr("Today") : days == 1 ? Texts::tr("Yesterday") : days > 1 && days < 7 ? l.toString(t.date(), u"dddd"_s) : l.toString(t.date(), QLocale::ShortFormat);
    return list ? (days == 0 ? clock : day) : day + u' ' + clock;
}

QVariantMap Texts::thread() const
{
    for (const QVariant &t : m_threads)
        if (t.toMap().value(u"id"_s) == m_current)
            return t.toMap();
    return {};
}

void Texts::reload()
{
    loadThreads();
    if (!m_current.isEmpty())
        loadMessages(0);
}

void Texts::loadThreads()
{
    const int turn = ++m_turn;
    m_loading = m_threads.isEmpty();
    PhoneClient::instance()->call(u"Threads"_s, {m_count}, [this, turn](const QString &answer, const QString &why) {
        if (turn != m_turn)
            return;
        m_loading = false;
        m_trouble = why;
        const QJsonObject o = QJsonDocument::fromJson(answer.toUtf8()).object();
        QVariantList now;
        for (const QJsonValue t : o[u"threads"].toArray()) {
            QStringList names;
            QVariantMap people;   // number -> name
            const QJsonArray who = t[u"who"].toArray();
            for (const QJsonValue p : who) {
                const QString name = phone::oneLine(p[u"name"].toString());
                names << (name.isEmpty() ? phone::oneLine(p[u"address"].toString()) : name);
                people.insert(p[u"address"].toString(), names.constLast());
            }
            const bool known = who.size() == 1 && !who[0][u"name"].toString().isEmpty();
            now << QVariantMap{{u"id"_s, t[u"id"].toString()}, {u"title"_s, names.isEmpty() ? tr("Unknown") : names.join(u", "_s)},
                               {u"initials"_s, known ? initials(names.value(0)) : QString()}, {u"text"_s, phone::oneLine(t[u"text"].toString())},
                               {u"time"_s, when(qint64(t[u"when"].toDouble()), true)}, {u"unread"_s, t[u"unread"].toInt()}, {u"out"_s, t[u"out"].toBool()},
                               {u"group"_s, who.size() > 1}, {u"people"_s, people}, {u"address"_s, who.size() == 1 ? who[0][u"address"].toString() : QString()}};
        }
        m_more = o[u"more"].toBool();
        if (!why.isEmpty() && why != u"gone" && why != u"off" && why != u"not-allowed" && !m_threads.isEmpty())
            return;   // late or busy: what is there is better than nothing
        m_threads = now;
        if (!why.isEmpty()) {   // what was the phone's goes when the phone does
            m_messages.clear();
            m_older = false;
            show();
        }
        // a text to a new number made this conversation
        if (!m_awaited.isEmpty())
            for (const QVariant &t : std::as_const(m_threads))
                if (t.toMap().value(u"address"_s) == m_awaited) {
                    m_awaited.clear();
                    for (Mine &m : m_mine)
                        if (m.thread.isEmpty())
                            m.thread = t.toMap().value(u"id"_s).toString();
                    open(t.toMap().value(u"id"_s).toString());
                    break;
                }
        show();   // now that it is known who is who
        Q_EMIT threadsChanged();
        Q_EMIT currentChanged();
    });
}

void Texts::loadMore()
{
    if (m_count < 100) {
        m_count = 100;   // as many as the phone names at once
        loadThreads();
    }
}

void Texts::open(const QString &thread)
{
    if (thread == m_current)
        return;
    m_current = thread;
    m_messages.clear();
    m_older = m_fetching = false;
    show();
    Q_EMIT currentChanged();
    if (!thread.isEmpty())
        loadMessages(0);
}

void Texts::loadOlder()
{
    const QJsonArray have = m_messages.value(m_current);
    if (m_older && !m_fetching && !have.isEmpty())
        loadMessages(qint64(have[0][u"when"].toDouble()));
}

void Texts::loadMessages(qint64 before)
{
    const QString thread = m_current;
    if (before)
        m_fetching = true;
    const qint64 to = before ? before : QDateTime::currentMSecsSinceEpoch() + 86400000LL * 365;   // a phone's clock may be ahead
    PhoneClient::instance()->call(u"Messages"_s, {thread, to, 50}, [this, thread, before](const QString &answer, const QString &why) {
        if (thread != m_current)
            return;
        if (before)
            m_fetching = false;
        if (!why.isEmpty())
            return;
        const QJsonObject o = QJsonDocument::fromJson(answer.toUtf8()).object();
        const QJsonArray got = o[u"messages"].toArray(), had = m_messages.value(thread);
        // joined by time; the same message once
        QHash<QString, QJsonObject> all;
        for (const QJsonArray &list : {had, got})
            for (const QJsonValue m : list)
                all.insert(m[u"id"].toString(), m.toObject());
        QList<QJsonObject> sorted = all.values();
        std::sort(sorted.begin(), sorted.end(), [](const QJsonObject &a, const QJsonObject &b) {
            const double x = a[u"when"].toDouble(), y = b[u"when"].toDouble();
            return x != y ? x < y : a[u"id"].toString() < b[u"id"].toString();
        });
        QJsonArray now;
        for (const QJsonObject &m : std::as_const(sorted))
            now.append(m);
        m_messages.insert(thread, now);
        if (before || had.isEmpty())
            m_older = o[u"more"].toBool();
        show();
    });
}

void Texts::show()
{
    QVariantList now;
    qint64 last = 0;
    const QVariantMap in = thread(), people = in.value(u"people"_s).toMap();
    const auto add = [&](const QString &id, bool out, const QString &text, qint64 at, const QString &from, int extras, const QString &state, const QString &why) {
        QVariantMap m{{u"id"_s, id}, {u"out"_s, out}, {u"text"_s, text}, {u"from"_s, from}, {u"extras"_s, extras}, {u"state"_s, state}, {u"why"_s, why}, {u"tail"_s, true}, {u"day"_s, QString()}};
        if (at - last > 3600000)   // an hour of silence gets its time, as on macOS
            m[u"day"_s] = when(at, false);
        else if (!now.isEmpty() && now.last().toMap().value(u"out"_s).toBool() == out && now.last().toMap().value(u"from"_s).toString() == from) {
            QVariantMap before = now.last().toMap();
            before[u"tail"_s] = false;   // the same person goes on
            now.last() = before;
        }
        last = at;
        now << m;
    };
    for (const QJsonValue m : m_messages.value(m_current))
        add(m[u"id"].toString(), m[u"out"].toBool(), m[u"text"].toString(), qint64(m[u"when"].toDouble()), in.value(u"group"_s).toBool() ? people.value(m[u"from"].toString(), phone::oneLine(m[u"from"].toString())).toString() : QString(),
            m[u"extras"].toInt(), m[u"failed"].toBool() ? u"failed"_s : QString(), m[u"failed"].toBool() ? tr("Not delivered") : QString());
    for (const Mine &m : std::as_const(m_mine))
        if (m.thread == m_current)
            add(m.id, true, m.text, m.when, {}, 0, m.failed ? u"failed"_s : u"sending"_s, m.why);
    if (now == m_shown)
        return;
    m_shown = now;
    Q_EMIT messagesChanged();
}

// ---------------------------------------------------------------- sending
int Texts::parts(const QString &text)
{
    return phone::smsParts(text);
}

bool Texts::isNumber(const QString &text)
{
    static const QRegularExpression form(u"\\A\\+?[0-9][0-9 ()./-]{1,30}\\z"_s);
    return form.match(text.trimmed()).hasMatch();
}

void Texts::send(const QString &text)
{
    const QVariantMap t = thread();
    const QString to = t.value(u"address"_s).toString();
    if (text.trimmed().isEmpty() || to.isEmpty())
        return;
    m_mine.append({QUuid::createUuid().toString(QUuid::WithoutBraces), to, m_current, text, {}, QDateTime::currentMSecsSinceEpoch()});
    show();
    dispatch(m_mine.constLast());
}

bool Texts::begin(const QString &to, const QString &text)
{
    if (!isNumber(to) || text.trimmed().isEmpty())
        return false;
    QString number = to.trimmed();
    number.remove(QRegularExpression(u"[ ()./-]"_s));
    m_awaited = number;
    m_mine.append({QUuid::createUuid().toString(QUuid::WithoutBraces), number, {}, text, {}, QDateTime::currentMSecsSinceEpoch()});
    open({});
    show();
    dispatch(m_mine.constLast());
    return true;
}

void Texts::dispatch(const Mine &mine)
{
    // The id stays the same when it is tried again: the phone sends each id once, so a lost answer can't send it twice
    PhoneClient::instance()->call(u"SendText"_s, {mine.id, mine.to, mine.text}, [this, id = mine.id](const QString &, const QString &why) {
        const auto it = std::find_if(m_mine.begin(), m_mine.end(), [&id](const Mine &m) { return m.id == id; });
        if (it == m_mine.end())
            return;
        if (why.isEmpty()) {
            m_mine.erase(it);
            m_soon.start();
            return;   // it comes back with the conversation
        }
        it->failed = true;
        it->why = why == u"gone" ? tr("The phone isn't connected") : why == u"not-allowed" || why == u"off" ? tr("Sending isn't allowed on the phone")
                : why == u"no-service" ? tr("The phone has no service") : why == u"no-answer" ? tr("The phone didn't answer. It may have been sent") : tr("Not sent");
        show();
    });
}

void Texts::again(const QString &id)
{
    for (Mine &m : m_mine)
        if (m.id == id && m.failed) {
            m.failed = false;
            m.why.clear();
            show();
            dispatch(m);
            return;
        }
}

void Texts::drop(const QString &id)
{
    m_mine.removeIf([&id](const Mine &m) { return m.id == id && m.failed; });
    show();
}
