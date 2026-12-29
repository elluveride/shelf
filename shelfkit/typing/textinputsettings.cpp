#include "textinputsettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>

#include <algorithm>

using namespace Qt::StringLiterals;

// As on a new Mac: all on
static constexpr struct { const char *key; bool fallback; } kOptions[] = {
    {"TextInput/accents", true}, {"TextInput/spelling", true}, {"TextInput/smartQuotes", true}, {"TextInput/capitals", true},
    {"TextInput/keyboardNavigation", true}};   // a Mac's is off; here Tab has always reached every control

TextInputSettings *TextInputSettings::instance()
{
    static QPointer<TextInputSettings> one;
    if (!one)
        one = new TextInputSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/shelf/textinput.conf"_s, qApp);
    return one;
}

TextInputSettings::TextInputSettings(const QString &file, QObject *parent) : QObject(parent), m_file(file)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(60);
    connect(&m_soon, &QTimer::timeout, this, [this] { watch(); read(); });
    connect(&m_watch, &QFileSystemWatcher::fileChanged, &m_soon, qOverload<>(&QTimer::start));
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_soon, qOverload<>(&QTimer::start));
    for (int i = 0; i < Count; ++i)
        m_on[i] = kOptions[i].fallback;
    watch();
    read();
}

// QSettings writes a new file each time, so the folder is watched too; before there is one, the folder above it
void TextInputSettings::watch()
{
    const QString dir = QFileInfo(m_file).absolutePath();
    for (const QString &p : {m_file, dir, QFileInfo(dir).absolutePath()}) {
        if (!QFileInfo::exists(p))
            continue;
        if (!m_watch.files().contains(p) && !m_watch.directories().contains(p))
            m_watch.addPath(p);
        if (p == dir)
            break;
    }
}

void TextInputSettings::read()
{
    const QSettings s(m_file, QSettings::IniFormat);
    bool other = false;
    for (int i = 0; i < Count; ++i) {
        const bool on = s.value(QLatin1StringView(kOptions[i].key), kOptions[i].fallback).toBool();
        other = other || on != m_on[i];
        m_on[i] = on;
    }
    QList<Replacement> list;
    QSettings a(m_file, QSettings::IniFormat);
    for (int i = 0, n = std::min(a.beginReadArray(u"Replacements"_s), 2000); i < n; ++i) {
        a.setArrayIndex(i);
        if (const Replacement r{a.value("replace").toString(), a.value("with").toString()}; valid(r))
            list << r;
    }
    other = other || list != m_replacements;
    m_replacements = list;
    if (other)
        Q_EMIT changed();
}

void TextInputSettings::set(Option o, bool on)
{
    if (m_on[o] == on)
        return;
    {
        QSettings s(m_file, QSettings::IniFormat);
        s.setValue(QLatin1StringView(kOptions[o].key), on);
    }
    watch();
    read();
}

bool TextInputSettings::valid(const Replacement &r)
{
    return !r.first.isEmpty() && r.first != r.second && r.first.size() <= 100 && r.second.size() <= 2000
        && std::none_of(r.first.cbegin(), r.first.cend(), [](QChar c) { return c.isSpace(); });
}

void TextInputSettings::setReplacements(const QList<Replacement> &list)
{
    if (list == m_replacements)
        return;
    {
        QSettings s(m_file, QSettings::IniFormat);
        s.remove(u"Replacements"_s);
        s.beginWriteArray(u"Replacements"_s, int(list.size()));
        for (int i = 0; i < list.size(); ++i) {
            s.setArrayIndex(i);
            s.setValue("replace", list.at(i).first);
            s.setValue("with", list.at(i).second);
        }
        s.endArray();
    }
    watch();
    read();
}

void TextInputSettings::followNavigation()
{
    const auto apply = [this] { QGuiApplication::styleHints()->setTabFocusBehavior(on(Navigation) ? Qt::TabFocusAllControls : Qt::TabFocusBehavior(Qt::TabFocusTextControls | Qt::TabFocusListControls)); };
    connect(this, &TextInputSettings::changed, qApp, apply);
    if (!on(Navigation))   // else as Qt has it
        apply();
}
