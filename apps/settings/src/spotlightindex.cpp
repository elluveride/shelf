#include "spotlightindex.h"
#include "commandrunner.h"
#include "kdeconfig.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

SpotlightIndex::SpotlightIndex(QObject *parent)
    : SpotlightIndex(CommandRunner::system(), parent)
{
}

SpotlightIndex::SpotlightIndex(CommandRunner *runner, QObject *parent)
    : QObject(parent), m_runner(runner)
{
    refresh();
}

SpotlightIndex *SpotlightIndex::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new SpotlightIndex(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

QVariantMap SpotlightIndex::parseStatus(const QString &out)
{
    QVariantMap m;
    if (out.contains(u"currently disabled"_s, Qt::CaseInsensitive) || out.contains(u"is disabled"_s, Qt::CaseInsensitive))
        m[u"state"_s] = u"disabled"_s;
    else if (out.contains(u"is running"_s, Qt::CaseInsensitive))
        m[u"state"_s] = u"running"_s;
    else if (out.contains(u"not running"_s, Qt::CaseInsensitive))
        m[u"state"_s] = u"stopped"_s;
    else
        m[u"state"_s] = u"error"_s;
    static const QRegularExpression files(u"Total files indexed:\\s*([\\d,.\\s]+?)\\s*$"_s, QRegularExpression::MultilineOption);
    static const QRegularExpression size(u"Current size of index is\\s*(.+?)\\s*$"_s, QRegularExpression::MultilineOption);
    static const QRegularExpression st(u"Indexer state:\\s*(.+?)\\s*$"_s, QRegularExpression::MultilineOption);
    if (const auto f = files.match(out); f.hasMatch())
        m[u"files"_s] = f.captured(1);
    if (const auto s = size.match(out); s.hasMatch())
        m[u"size"_s] = s.captured(1);
    if (const auto s = st.match(out); s.hasMatch())
        m[u"indexerState"_s] = s.captured(1);
    return m;
}

QString SpotlightIndex::shortcut() const
{
    const QString s = KdeConfig::prettyShortcut(KdeConfig::read(u"kglobalshortcutsrc"_s, u"shelf-shell"_s, u"spotlight"_s));
    return s.isEmpty() ? u"⌘ Space"_s : s;   // ShellState's default
}

void SpotlightIndex::refresh()
{
    if (!m_runner->hasProgram(u"balooctl6"_s)) {
        m_state = u"unavailable"_s;
        m_summary.clear();
        Q_EMIT changed();
        return;
    }
    m_runner->run(u"balooctl6"_s, {u"status"_s}, 8000, this, [this](int code, const QString &out) {
        const QVariantMap m = parseStatus(out);
        m_state = code < 0 && out.isEmpty() ? u"error"_s : m.value(u"state"_s).toString();
        QStringList bits;
        if (m_state == u"running" && m.contains(u"files"_s))
            bits << tr("%1 files indexed").arg(m.value(u"files"_s).toString());
        if (m_state == u"running" && m.contains(u"size"_s))
            bits << m.value(u"size"_s).toString();
        m_summary = bits.join(u" · "_s);
        Q_EMIT changed();
    });
}

void SpotlightIndex::setIndexingEnabled(bool on)
{
    if (m_busy || m_state == u"unavailable")
        return;
    m_busy = true;
    Q_EMIT changed();
    m_runner->run(u"balooctl6"_s, {on ? u"enable"_s : u"disable"_s}, 20000, this, [this](int, const QString &) {
        m_busy = false;
        refresh();
    });
}
