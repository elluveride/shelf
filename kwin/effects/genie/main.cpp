// SPDX-License-Identifier: GPL-2.0-or-later
#include "genie.h"

namespace KWin
{
KWIN_EFFECT_FACTORY_SUPPORTED(ShelfGenieEffect, "metadata.json", return ShelfGenieEffect::supported();)
} // namespace KWin

#include "main.moc"
