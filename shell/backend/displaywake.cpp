#include "displaywake.h"

DisplayWake::DisplayWake(std::function<bool()> mayLight, QObject *parent, int stayMs)
    : QObject(parent), m_mayLight(std::move(mayLight))
{
    m_dark.setSingleShot(true);
    m_dark.setInterval(stayMs);
    connect(&m_dark, &QTimer::timeout, this, &DisplayWake::dark);
}

void DisplayWake::arrived(uint id, bool quiet)
{
    // An update of an older one (a download's progress) lights nothing, or the display would never go dark again
    const bool isNew = id > m_newest;
    m_newest = std::max(m_newest, id);
    if (quiet || !isNew || (!m_asleep && !lit()) || !m_mayLight()) return;
    const bool first = !lit();
    m_dark.start();
    if (first) Q_EMIT light();
    Q_EMIT lateBanner(id);
}

void DisplayWake::setAsleep(bool asleep)
{
    m_asleep = asleep;
    if (asleep) m_dark.stop();   // somebody turned it off meanwhile
}

void DisplayWake::setUsed() { m_dark.stop(); }
