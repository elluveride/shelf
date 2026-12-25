#include "keyboard.h"
#include "kdeconfig.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>

#include <cmath>

using namespace Qt::StringLiterals;

static void kwinReconfigure()
{
    QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/KWin"_s, u"org.kde.KWin"_s, u"reconfigure"_s), 2000);
}

KeyboardBackend::KeyboardBackend(QObject *parent)
    : KeyboardBackend(kwinReconfigure, true, u"/usr/share/X11/xkb/rules/evdev.lst"_s, parent)
{
}

KeyboardBackend::KeyboardBackend(Reconfigure reconfigure, bool notify, const QString &xkbRules, QObject *parent)
    : QObject(parent), m_reconfigure(std::move(reconfigure)), m_notify(notify), m_xkbRules(xkbRules)
{
}

KeyboardBackend *KeyboardBackend::create(QQmlEngine *, QJSEngine *)
{
    static auto *instance = new KeyboardBackend(nullptr);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

int KeyboardBackend::nearestIndex(const QVariantList &stops, double value, int from)
{
    int best = from;
    double bestDist = 1e18;
    for (int i = from; i < stops.size(); ++i) {
        const double d = std::abs(stops[i].toDouble() - value);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

bool KeyboardBackend::repeatEnabled() const
{
    const QString mode = KdeConfig::read(u"kcminputrc"_s, u"Keyboard"_s, u"KeyRepeat"_s, u"repeat"_s);
    return mode != u"nothing";
}

int KeyboardBackend::rateIndex() const
{
    if (!repeatEnabled())
        return 0;
    const double rate = KdeConfig::read(u"kcminputrc"_s, u"Keyboard"_s, u"RepeatRate"_s, u"25"_s).toDouble();
    return nearestIndex(rateStops(), rate > 0 ? rate : 25, 1);
}

int KeyboardBackend::delayIndex() const
{
    const double delay = KdeConfig::read(u"kcminputrc"_s, u"Keyboard"_s, u"RepeatDelay"_s, u"600"_s).toDouble();
    return nearestIndex(delayStops(), delay > 0 ? delay : 600);
}

void KeyboardBackend::applied()
{
    if (m_reconfigure)
        m_reconfigure();
    Q_EMIT changed();
}

void KeyboardBackend::setRateIndex(int i)
{
    i = std::clamp(i, 0, int(rateStops().size()) - 1);
    if (i == rateIndex())
        return;
    if (i == 0) {
        KdeConfig::write(u"kcminputrc"_s, u"Keyboard"_s, u"KeyRepeat"_s, u"nothing"_s, m_notify);
    } else {
        KdeConfig::write(u"kcminputrc"_s, u"Keyboard"_s, u"RepeatRate"_s, rateStops()[i].toInt(), m_notify);
        KdeConfig::write(u"kcminputrc"_s, u"Keyboard"_s, u"KeyRepeat"_s, u"repeat"_s, m_notify);
    }
    applied();
}

void KeyboardBackend::setDelayIndex(int i)
{
    i = std::clamp(i, 0, int(delayStops().size()) - 1);
    if (i == delayIndex())
        return;
    KdeConfig::write(u"kcminputrc"_s, u"Keyboard"_s, u"RepeatDelay"_s, delayStops()[i].toInt(), m_notify);
    applied();
}

QHash<QString, QString> KeyboardBackend::parseXkbNames(const QString &lst)
{
    QHash<QString, QString> out;
    QString section;
    static const QRegularExpression variantRe(u"^\\s*(\\S+)\\s+(\\S+):\\s+(.+)$"_s);
    static const QRegularExpression layoutRe(u"^\\s*(\\S+)\\s+(.+)$"_s);
    for (const QString &raw : lst.split(u'\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith(u'!')) {
            section = line.mid(1).trimmed();
            continue;
        }
        if (line.isEmpty())
            continue;
        if (section == u"layout") {
            const auto m = layoutRe.match(line);
            if (m.hasMatch())
                out.insert(m.captured(1), m.captured(2).trimmed());
        } else if (section == u"variant") {
            const auto m = variantRe.match(line);
            if (m.hasMatch())
                out.insert(m.captured(2) + u'(' + m.captured(1) + u')', m.captured(3).trimmed());
        }
    }
    return out;
}

QVariantList KeyboardBackend::inputSources() const
{
    if (m_names.isEmpty()) {
        QFile f(m_xkbRules);
        if (f.open(QIODevice::ReadOnly))
            m_names = parseXkbNames(QString::fromUtf8(f.readAll()));
    }
    QStringList layouts = KdeConfig::read(u"kxkbrc"_s, u"Layout"_s, u"LayoutList"_s).split(u',', Qt::SkipEmptyParts);
    const QStringList variants = KdeConfig::read(u"kxkbrc"_s, u"Layout"_s, u"VariantList"_s).split(u',');
    const bool use = KdeConfig::read(u"kxkbrc"_s, u"Layout"_s, u"Use"_s, u"true"_s) != u"false";
    if (layouts.isEmpty() || !use)
        layouts = {u"us"_s};   // KWin's fallback keymap
    QVariantList out;
    for (int i = 0; i < layouts.size(); ++i) {
        const QString layout = layouts[i].trimmed();
        const QString variant = use ? variants.value(i).trimmed() : QString();
        QString name = variant.isEmpty() ? m_names.value(layout) : m_names.value(layout + u'(' + variant + u')');
        if (layout == u"us" && variant.isEmpty())
            name = u"U.S."_s;   // macOS's name for it
        if (name.isEmpty())
            name = variant.isEmpty() ? layout : layout + u" (" + variant + u')';
        out << QVariantMap{{u"layout"_s, layout}, {u"variant"_s, variant}, {u"name"_s, name}};
    }
    return out;
}

QString KeyboardBackend::inputSourcesText() const
{
    QStringList names;
    for (const QVariant &v : inputSources())
        names << v.toMap().value(u"name"_s).toString();
    return names.join(u", "_s);
}

QVariantList KeyboardBackend::parseShortcuts(const QString &text)
{
    QVariantList out;
    QString component, componentName;
    QVariantList pending;
    auto flush = [&] {
        for (QVariant &v : pending) {
            QVariantMap m = v.toMap();
            m[u"componentName"_s] = component == u"kwin" ? tr("Windows and Spaces") : component == u"shelf-shell" ? tr("Shelf")
                                    : component.contains(u"Keyboard Layout") ? tr("Input Sources") : componentName.isEmpty() ? component : componentName;
            out << m;
        }
        pending.clear();
    };
    for (const QString &raw : text.split(u'\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith(u'[') && line.endsWith(u']')) {
            flush();
            component = line.mid(1, line.size() - 2);
            componentName.clear();
            if (component.contains(u"][$"_s))   // KWin 6.8's own table of opposite actions ("[kwin][$InverseAction]"), no shortcuts
                component.clear();
            if (component.startsWith(u"services]["_s))   // per-desktop-file launch shortcuts: [services][app.desktop]
                component = component.mid(10);
            continue;
        }
        const qsizetype eq = line.indexOf(u'=');
        if (eq <= 0 || component.isEmpty())
            continue;
        const QString key = line.left(eq);
        QString value = line.mid(eq + 1);
        value.replace(u"\\t"_s, u"\t"_s).replace(u"\\s"_s, u" "_s).replace(u"\\\\"_s, u"\\"_s);   // KConfig escapes
        if (key == u"_k_friendly_name") {
            componentName = value;
            continue;
        }
        const QString pretty = KdeConfig::prettyShortcut(value);
        if (pretty.isEmpty())
            continue;
        QString desc = value.section(u',', 2, -1);
        if (desc.isEmpty())
            desc = key;
        // no description at all, only what the program calls it ("MoveZoomDown", "view_zoom_out"): nothing a person can use
        static const QRegularExpression internal(u"^[A-Za-z]+(_[a-z]+)+$|^[A-Z][a-z]+([A-Z][a-z]+)+$"_s);
        if (component == u"kwin" && internal.match(desc).hasMatch())
            continue;
        if (component == u"kwin" && !desc.startsWith(u"Peek"))   // the desktops are Spaces here
            desc.replace(u"Desktop"_s, u"Space"_s).replace(u"Current desktop"_s, u"This Space"_s);
        pending << QVariantMap{{u"component"_s, component}, {u"action"_s, key}, {u"description"_s, desc}, {u"shortcut"_s, pretty}};
    }
    flush();
    return out;
}

QVariantList KeyboardBackend::shortcuts() const
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kglobalshortcutsrc"_s);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return parseShortcuts(QString::fromUtf8(f.readAll()));
}
