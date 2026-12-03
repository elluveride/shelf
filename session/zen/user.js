// shelf-zen: Zen Browser prefs for the Shelf desktop (macOS 27 look). Installed by `shelf-zen install` as a
// marked block inside <profile>/user.js; everything outside the block is left alone. Remove the block (or run
// `shelf-zen uninstall`) to undo; Zen keeps the last values in prefs.js until you reset them in about:config.

// Load chrome/userChrome.css (which imports chrome/shelf-zen.css).
user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);

// Client-side decorations: Zen draws the window controls itself, in the sidebar's top row, with no separate
// title bar (as Zen does on macOS). 1 = tabs/toolbar in the title bar.
user_pref("browser.tabs.inTitlebar", 1);
// Window controls on the left like macOS, even when GTK's decoration-layout puts them on the right.
// (Zen also flips them by itself when GTK's layout is reversed, e.g. button-layout 'close,minimize,maximize:'.)
user_pref("zen.view.experimental-force-window-controls-left", true);
user_pref("zen.view.experimental-no-window-controls", false);
// Keep the lights visible, not only when hovering the sidebar.
user_pref("zen.view.hide-window-controls", false);
// Rounded bottom corners on the GTK window (Shelf's compositor also rounds CSD windows to 15 pt).
user_pref("widget.gtk.rounded-bottom-corners.enabled", true);

// Appearance follows the system: 2 = automatic (Shelf sets the portal color-scheme and gsettings).
user_pref("zen.view.window.scheme", 2);
user_pref("layout.css.prefers-color-scheme.content-override", 2);

// macOS-like scrolling and scrollbars.
user_pref("widget.gtk.overlay-scrollbars.enabled", true);
user_pref("general.smoothScroll", true);

// Global menu: Firefox can export its menu bar over DBusMenu (KDE appmenu protocol on Wayland), which Shelf's
// menu bar shows like any KDE app's menus.
user_pref("widget.gtk.global-menu.enabled", true);
user_pref("widget.gtk.global-menu.wayland.enabled", true);
