#include "textinputsettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

// As on a new Mac: all on
static constexpr struct { const char *key; bool fallback; } kOptions[] = {
    {"TextInput/accents", true}, {"TextInput/spelling", true}, {"TextInput/smartQuotes", true}, {"TextInput/capitals", true}};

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
    for (int i = 0; i < 4; ++i)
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
    for (int i = 0; i < 4; ++i) {
        const bool on = s.value(QLatin1StringView(kOptions[i].key), kOptions[i].fallback).toBool();
        other = other || on != m_on[i];
        m_on[i] = on;
    }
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
