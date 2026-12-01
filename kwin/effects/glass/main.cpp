// SPDX-License-Identifier: GPL-2.0-or-later
#include "glass.h"

namespace KWin
{
KWIN_EFFECT_FACTORY_SUPPORTED_ENABLED(ShelfGlassEffect,
                                      "metadata.json",
                                      return ShelfGlassEffect::supported();
                                      ,
                                      return ShelfGlassEffect::enabledByDefault();)
} // namespace KWin

#include "main.moc"
