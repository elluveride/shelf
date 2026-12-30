/*
    shelf-glass: Shelf's shadow for windows that draw their own frame (GTK header bars, Electron, Firefox).
    SPDX-License-Identifier: GPL-2.0-or-later

    Such an app paints its shadow into a margin around its window. The glass effect rounds the window to Shelf's radius, and KWin
    cuts everything outside that shape away, the app's shadow with it. This item lies under the window and draws the one
    shelf-decoration gives all others. Only for windows with such a margin: one without never asked for a shadow (overlays,
    splash screens), and one with a shadow from KWin (Shelf's own apps) has it already.
*/
#pragma once

#include "scene/imageitem.h"

namespace KWin
{
class Window;

class CsdShadow : public ImageItem
{
public:
    CsdShadow(Window *window, bool dark);

    void setDark(bool dark);
    static bool wanted(const Window *window);

protected:
    WindowQuadList buildQuads(ItemRenderer *renderer) const override;

private:
    void updatePicture();
    void updateGeometry();
    void updateVisibility();

    Window *const m_window;
    bool m_dark;
    int m_pad = 0;
};

} // namespace KWin
