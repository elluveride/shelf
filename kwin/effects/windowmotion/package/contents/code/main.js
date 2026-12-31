/*
    KWin - the KDE window manager
    This file is part of the KDE project.

    SPDX-FileCopyrightText: 2018, 2021 Vlad Zahorodnii <vlad.zahorodnii@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// How macOS 27 opens and closes windows (design/reference-pack/web/27/SPEC-desktop-motion.md 1). After KWin's scale effect,
// which has one duration and one curve for everything: here the zoom overshoots a little, the window is opaque long before
// it has settled, and closing takes two frames. Below that: zooming and full screen. Values: design/tokens.json
// motion.window* and fullScreen*, through kwinrc-motion.

"use strict";

const blacklist = {
    // The logout screen has to be animated only by the logout effect.
    "ksmserver ksmserver": [],
    "ksmserver-logout-greeter ksmserver-logout-greeter": [],

    // KDE Plasma splash screen has to be animated only by the login effect.
    "ksplashqml ksplashqml": [],

    "spectacle org.kde.spectacle": ["region-editor"],
};

// KWin's timeline runs long, by how much depends on the display's refresh rate: shelf-glass knows it (glass.cpp, StretchRole)
// and leaves the factor on every window. The last one seen stands in for a window so new that it has none yet.
let stretch = 1;
function played(window, ms) {
    const s = window.data(0x53480001);
    if (s >= 1 && s < 2) {
        stretch = s;
    }
    return Math.round(ms / stretch);
}

class WindowMotion {
    constructor() {
        effect.configChanged.connect(this.loadConfig.bind(this));
        effect.animationEnded.connect(this.slotAnimationEnded.bind(this));
        effects.windowAdded.connect(this.slotWindowAdded.bind(this));
        effects.windowClosed.connect(this.slotWindowClosed.bind(this));
        effects.windowDataChanged.connect(this.slotWindowDataChanged.bind(this));

        this.loadConfig();
    }

    loadConfig() {
        this.openDuration = animationTime(effect.readConfig("OpenDuration", 260));
        this.fadeDuration = animationTime(effect.readConfig("OpenFadeDuration", 45));
        this.closeDuration = animationTime(effect.readConfig("CloseDuration", 35));
        this.inScale = effect.readConfig("InScale", 0.98);
        this.outScale = effect.readConfig("OutScale", 0.985);
    }

    static isAnimated(window) {
        // We don't want to animate most of plasmashell's windows, yet, some
        // of them we want to, for example, Task Manager Settings window.
        // The problem is that all those window share single window class.
        // So, the only way to decide whether a window should be animated is
        // to use a heuristic: if a window has decoration, then it's most
        // likely a dialog or a settings window so we have to animate it.
        if (window.windowClass == "plasmashell plasmashell"
                || window.windowClass == "plasmashell org.kde.plasmashell") {
            return window.hasDecoration;
        }

        const blacklistedTags = blacklist[window.windowClass];
        if (blacklistedTags && (blacklistedTags.length === 0 || blacklistedTags.includes(window.tag))) {
            return false;
        }

        if (window.hasDecoration) {
            return true;
        }

        // Don't animate combobox popups, tooltips, popup menus, etc.
        if (window.popupWindow) {
            return false;
        }

        // Don't animate the outline and the screenlocker as it looks bad.
        if (window.lockScreen || window.outline) {
            return false;
        }

        // Override-redirect windows are usually used for user interface
        // concepts that are not expected to be animated by this effect.
        if (!window.managed) {
            return false;
        }

        return window.normalWindow || window.dialog;
    }

    // Sent once for the scale and once for the opacity, and the fade in ends long before the zoom.
    slotAnimationEnded(window) {
        if (!window.motionsLeft) {   // WindowZoom's
            return;
        }
        window.motionsLeft -= 1;
        if (window.motionsLeft <= 0) {
            this.cleanupForcedRoles(window);
        }
    }

    setupForcedRoles(window) {
        window.motionsLeft = 2;
        window.setData(Effect.WindowForceBackgroundContrastRole, true);
        window.setData(Effect.WindowForceBlurRole, true);
    }

    cleanupForcedRoles(window) {
        window.setData(Effect.WindowForceBackgroundContrastRole, null);
        window.setData(Effect.WindowForceBlurRole, null);
    }

    slotWindowAdded(window) {
        if (effects.hasActiveFullScreenEffect) {
            return;
        }
        if (!WindowMotion.isAnimated(window)) {
            return;
        }
        if (!window.visible) {
            return;
        }
        if (effect.isGrabbed(window, Effect.WindowAddedGrabRole)) {
            return;
        }
        this.setupForcedRoles(window);
        window.scaleInAnimation = animate({
            window: window,
            animations: [
                {
                    type: Effect.Scale,
                    curve: QEasingCurve.OutBack,
                    duration: played(window, this.openDuration),
                    from: this.inScale
                },
                {
                    type: Effect.Opacity,
                    curve: QEasingCurve.Linear,
                    duration: played(window, this.fadeDuration),
                    from: 0
                }
            ]
        });
    }

    slotWindowClosed(window) {
        if (effects.hasActiveFullScreenEffect) {
            return;
        }
        if (!WindowMotion.isAnimated(window)) {
            return;
        }
        if (!window.visible || window.skipsCloseAnimation) {
            return;
        }
        if (effect.isGrabbed(window, Effect.WindowClosedGrabRole)) {
            return;
        }
        if (window.scaleInAnimation) {
            cancel(window.scaleInAnimation);
            delete window.scaleInAnimation;
        }
        this.setupForcedRoles(window);
        window.scaleOutAnimation = animate({
            window: window,
            curve: QEasingCurve.Linear,
            duration: played(window, this.closeDuration),
            animations: [
                {
                    type: Effect.Scale,
                    to: this.outScale
                },
                {
                    type: Effect.Opacity,
                    to: 0
                }
            ]
        });
    }

    slotWindowDataChanged(window, role) {
        if (role == Effect.WindowAddedGrabRole) {
            if (window.scaleInAnimation && effect.isGrabbed(window, role)) {
                cancel(window.scaleInAnimation);
                delete window.scaleInAnimation;
                this.cleanupForcedRoles(window);
            }
        } else if (role == Effect.WindowClosedGrabRole) {
            if (window.scaleOutAnimation && effect.isGrabbed(window, role)) {
                cancel(window.scaleOutAnimation);
                delete window.scaleOutAnimation;
                this.cleanupForcedRoles(window);
            }
        }
    }
}

// Zoom (title bar double-click, the green button's Fill) and full screen: the window goes from one rectangle to the other
// while its old picture fades (SPEC-desktop-motion.md 15 and 16). After KWin's maximize and fullscreen effects, which it
// replaces: those share one duration, and a zoom turned round half way jumped to the full size first. Here every way starts
// from where the window is seen.
const outCubic = (t) => 1 - Math.pow(1 - t, 3);
const outExpo = (t) => t >= 1 ? 1 : 1.001 * (1 - Math.pow(2, -10 * t));

class WindowZoom {
    constructor() {
        effect.configChanged.connect(this.loadConfig.bind(this));
        effect.animationEnded.connect(this.slotAnimationEnded.bind(this));
        effects.windowAdded.connect(this.manage.bind(this));
        for (const window of effects.stackingOrder) {
            this.manage(window);
        }
        this.loadConfig();
    }

    loadConfig() {
        this.zoomDuration = animationTime(effect.readConfig("ZoomDuration", 280));
        this.fadeDuration = animationTime(effect.readConfig("ZoomFadeDuration", 100));
        this.fullScreenInDuration = animationTime(effect.readConfig("FullScreenInDuration", 680));
        this.fullScreenOutDuration = animationTime(effect.readConfig("FullScreenOutDuration", 640));
    }

    manage(window) {
        window.lastGeometry = WindowZoom.rect(window.geometry);
        window.windowFrameGeometryChanged.connect(this.slotGeometryChanged.bind(this));
        window.windowMaximizedStateAboutToChange.connect(this.slotAboutToZoom.bind(this));
        window.windowMaximizedStateChanged.connect(this.slotZoomed.bind(this));
        window.windowFullScreenChanged.connect(this.slotFullScreen.bind(this));
    }

    static rect(g) {
        return { x: g.x, y: g.y, width: g.width, height: g.height };
    }

    static sameSize(a, b) {
        return a.width == b.width && a.height == b.height;
    }

    // Where the window is seen right now: on its way, or at rest (null).
    static seen(window) {
        const m = window.zoomMotion;
        if (!m) {
            return null;
        }
        const p = m.curve(Math.min(1, Math.max(0, (Date.now() - m.start) / m.duration)));
        const at = (key) => m.from[key] + (m.to[key] - m.from[key]) * p;
        return { x: at("x"), y: at("y"), width: at("width"), height: at("height") };
    }

    stop(window) {
        if (window.zoomAnimation) {
            cancel(window.zoomAnimation);
            delete window.zoomAnimation;
        }
        if (window.zoomFade) {
            cancel(window.zoomFade);
            delete window.zoomFade;
        }
        delete window.zoomMotion;
        window.setData(Effect.WindowForceBlurRole, null);
    }

    move(window, from, duration, curve, easing) {
        const to = WindowZoom.rect(window.geometry);
        if (window.zoomAnimation) {
            cancel(window.zoomAnimation);
            delete window.zoomAnimation;
        }
        if (duration <= 0 || from.width <= 0 || from.height <= 0
                || (WindowZoom.sameSize(from, to) && from.x == to.x && from.y == to.y)) {
            delete window.zoomMotion;
            return;
        }
        window.setData(Effect.WindowForceBlurRole, true);
        window.zoomMotion = { from: from, to: to, start: Date.now(), duration: duration, curve: curve };
        window.zoomAnimation = animate({
            window: window,
            duration: played(window, duration),
            curve: easing,
            animations: [{
                type: Effect.Size,
                from: { value1: from.width, value2: from.height },
                to: { value1: to.width, value2: to.height }
            }, {
                type: Effect.Translation,
                from: {
                    value1: from.x + from.width / 2 - to.x - to.width / 2,
                    value2: from.y + from.height / 2 - to.y - to.height / 2
                },
                to: { value1: 0, value2: 0 }
            }]
        });
    }

    fade(window) {
        if (this.fadeDuration <= 0 || (window.zoomFade && retarget(window.zoomFade, 1.0, played(window, this.fadeDuration)))) {
            return;
        }
        window.zoomFade = animate({
            window: window,
            duration: played(window, this.fadeDuration),
            curve: QEasingCurve.Linear,
            animations: [{ type: Effect.CrossFadePrevious, from: 0.0, to: 1.0 }]
        });
    }

    slotAboutToZoom(window) {
        if (!window.visible || window.fullScreen) {
            return;
        }
        window.zoomFrom = WindowZoom.seen(window) || WindowZoom.rect(window.geometry);
        this.fade(window);
    }

    slotZoomed(window) {
        const from = window.zoomFrom;
        delete window.zoomFrom;
        if (!from || !window.visible || window.fullScreen) {
            return;
        }
        this.move(window, from, this.zoomDuration, outCubic, QEasingCurve.OutCubic);
    }

    slotFullScreen(window) {
        if (!window.visible) {
            return;
        }
        const now = window.geometry;
        // the new size can come before this signal or after it
        const last = WindowZoom.sameSize(window.lastGeometry, now) ? window.olderGeometry : window.lastGeometry;
        const cut = window.zoomCut && Date.now() - window.zoomCut.at < 100 ? window.zoomCut.rect : null;
        delete window.zoomCut;
        const from = WindowZoom.seen(window) || cut || last;
        window.olderGeometry = window.lastGeometry;
        window.lastGeometry = WindowZoom.rect(now);
        if (!from) {
            return;
        }
        this.move(window, from, window.fullScreen ? this.fullScreenInDuration : this.fullScreenOutDuration, outExpo, QEasingCurve.OutExpo);
        if (!window.resize) {
            this.fade(window);
        }
    }

    slotGeometryChanged(window, oldGeometry) {
        const now = window.geometry;
        // resized by something else on its way: be where it really is. Leaving full screen half way in comes here first,
        // so keep where it was seen for slotFullScreen.
        const m = window.zoomMotion;
        if (m && !WindowZoom.sameSize(now, oldGeometry) && !WindowZoom.sameSize(now, m.to)) {
            window.zoomCut = { rect: WindowZoom.seen(window), at: Date.now() };
            this.stop(window);
        }
        // An X11 window that goes full screen under a menu bar that stays gets two sizes at once (shelf-glass,
        // fullscreenroom.h): nobody saw the first, so it still comes from where it was before.
        const unseen = window.changedAt && Date.now() - window.changedAt < 20 && WindowZoom.sameSize(oldGeometry, window.lastGeometry);
        if (!unseen) {
            window.olderGeometry = WindowZoom.rect(oldGeometry);
        }
        window.changedAt = Date.now();
        window.lastGeometry = WindowZoom.rect(now);
    }

    slotAnimationEnded(window) {
        const m = window.zoomMotion;
        if (m && Date.now() - m.start >= m.duration - 20) {
            delete window.zoomMotion;
            delete window.zoomAnimation;
            window.setData(Effect.WindowForceBlurRole, null);
        }
    }
}

new WindowMotion();
new WindowZoom();
