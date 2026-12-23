#include "tilemenutrigger.h"

TileMenuTrigger::TileMenuTrigger(QObject *parent)
    : QObject(parent)
    , m_button(this, [this] { return m_anchor; })
{
}
