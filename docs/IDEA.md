Shelf Desktop — MVP Spec
A from-scratch reimplementation of the macOS 27 Golden Gate desktop for Arch Linux. Personal use only.
Nov 30, 2026 · @Tanner Campbell
1. Summary and scope
Shelf is a from-scratch Linux reimplementation of the macOS 27 Golden Gate desktop: its shell, its first-party system apps, its look and its muscle memory. It runs on Arch with an Apple asset pack the owner supplies locally. Estimate: 6–9 months for one experienced Qt/C++ developer to a daily-drivable 1.0.
What "being Golden Gate" means here. macOS binaries cannot run on Linux, so Shelf is a clone, not macOS. The bar is: everything the user sees, clicks, types or hears is Golden Gate's, with Apple's real fonts, cursors, icons, wallpapers and sounds. Nothing visible may be a restyled KDE or GNOME app. KDE Frameworks and Plasma services are used only as invisible plumbing (networking, audio, Bluetooth, power, displays).
Personal use. Shelf is private and never published. Apple assets are loaded from a local folder (4.1) and never committed to the repo, so the repo itself stays clean if it is ever shared with a second developer.
Goals
• A side-by-side screenshot of Shelf and Golden Gate is indistinguishable at a glance, in light and dark mode.
• Every system surface uses Apple's names and layout: Apple-style menu, Finder, Spotlight, Control Center, Notification Center, Apps, Mission Control, System Settings.
• macOS muscle memory works unchanged: Cmd shortcuts, trackpad gestures, Cmd+Space, Cmd+Tab, Cmd+Q, Cmd+Shift+4.
• A Jarvis-style assistant on Claude Opus 5.5 replaces Siri and can operate the desktop (7).
• Runs at the monitor's native refresh (200 Hz on the owner's Gawfolk GF240A) on the open-source NVIDIA stack (8).
• Survives a routine pacman -Syu without breaking; the stock Plasma and Hyprland sessions keep working beside it.
Non-goals
• Running macOS apps, iCloud, iMessage, FaceTime, AirDrop, Continuity.
• Cloning content apps (Safari, Mail, Music, Photos, Messages). Firefox, Thunderbird and similar run as normal apps with Shelf window chrome.
• X11. Wayland only.
Daily-use acceptance bar
1.0 is done when the owner uses Shelf as the only desktop for 14 consecutive days with zero shell crashes, and Wi-Fi, Bluetooth, audio switching, multi-monitor hotplug, sleep/resume, lock, notifications, screenshots, app install, Flatpak apps and 200 Hz output all work.
2. Design target: Golden Gate specifically
Golden Gate (macOS 27, released 14 Sep 2026) keeps Tahoe's Liquid Glass but makes it calmer and more legible. Where Golden Gate and Tahoe differ, match Golden Gate. Sources: MacRumors roundup, MacRumors WWDC announcement, Macworld Golden Gate vs Tahoe.
Area
Golden Gate behaviour
What Shelf must do
Glass material
Less see-through than Tahoe; busy backgrounds diffused more; darker edges and brighter specular highlights
Glass shader with high blur, saturation boost, edge darkening and top-edge highlight (4.3)
Transparency control
Liquid Glass slider in Settings > Appearance, clear to tinted
One glassOpacity value (0–1) driving every glass surface live
Window corners
One radius for all windows, much less rounded than Tahoe
One radius token; compositor clips every window to it
Window shadows
Active window easier to spot
Distinct active vs inactive shadow presets
Toolbars
Unified toolbar band at the top of every app
All Shelf apps use one toolbar component; third-party windows get a matching title band
Sidebars
Edge-to-edge, not floating, no extra shadow; icons coloured again
Shared sidebar component, full height, coloured SF Symbols-style icons
Menus
Icons only on some common actions
Menu items text-only except an allowlist
Spotlight
Cmd+Space opens "Search or Ask": a pill that expands into results with rich cards
Pill that grows into results; Ask half driven by the Opus agent (7)
Apps (ex-Launchpad)
Category tiles or name list, icons or list view, Suggestions row
Same view (5.8)
Wallpapers
Animate on unlock; usable as screen saver
Unlock zoom/unblur animation; wallpaper screen saver
HDR
UI uses HDR for depth
Stretch: brighter highlights when KWin HDR is on
Reference capture is a hard prerequisite. Before M2, the owner provides a reference pack: Golden Gate screenshots at 1x and 2x, light and dark, of every surface in sections 5 and 6, plus short screen recordings of each animation. All pixel values in this spec are starting points to be measured against that pack.
3. Architecture
Decision: stock KWin (Wayland) as compositor, Plasma 6 background services as hidden plumbing, and everything visible written by us in Qt 6 / QML on a shared UI toolkit called ShelfKit (our AppKit). No Plasma UI is ever shown in a Shelf session.
Why this stack
• The global menu bar is the hardest macOS trait on Linux. KWin is the only Wayland compositor with a working global-menu pipeline (appmenu protocol + DBusMenu). Hyprland, Sway and GNOME have none.
• KWin's effects API gives glass, corner clipping, shadows, Mission Control, Spaces and touchpad gestures without forking the compositor, so Arch updates don't strand us.
• Plasma's services are libraries we can call without showing any Plasma UI: NetworkManagerQt, BluezQt, PulseAudioQt, PowerDevil, KScreen, libtaskmanager, libnotificationmanager, KRunner, Baloo, KIO, polkit-kde-agent. Rewriting these is where hobby desktops die.
• Rejected: Hyprland (no server-side decorations, no global menu, plugin API breaks every release); GNOME/Mutter (extensions break every cycle, no global menu); writing our own compositor (years of work before the first useful screenshot).
Components
Component
What it is
Built on
ShelfKit
Shared QML + C++ toolkit: window chrome, toolbar, sidebar, buttons, popovers, sheets, lists, SF Symbols-style icon component, glass material, springs
Qt Quick, Qt Quick Controls (custom style)
shelf-shell
One process hosting menu bar, Dock, Spotlight, Control Center, Notification Center, Apps, HUDs, desktop icons; each is a layer-shell surface
ShelfKit, LayerShellQt, libtaskmanager, libnotificationmanager, KRunner, NetworkManagerQt, BluezQt, PulseAudioQt, MPRIS
shelf-glass
C++ KWin effect: glass, corner clipping, shadows
KWin effects API (Better Blur / kwin-effects-forceblur as fork reference)
shelf-decoration
C++ KDecoration plugin: traffic lights and title band for third-party windows
KDecoration API
shelf-missioncontrol
KWin QML effect: Mission Control, App Exposé, Spaces, Show Desktop
Fork of KWin Overview
shelf-switcher
KWin TabBox QML: Cmd+Tab
KWin TabBox
shelf-wm
KWin script: Hide, fullscreen Spaces, Cmd+Q-all-windows; D-Bus org.shelf.WindowManager
KWin scripting
First-party apps
Finder, System Settings, Quick Look, Preview, Activity Monitor, TextEdit, Calculator, Terminal, Screenshot, Archive Utility (section 6)
ShelfKit, KIO, Poppler, QtMultimedia
shelf-agent
Opus 5.5 assistant daemon + its UI in Spotlight and its own app (section 7)
Anthropic Messages API, whisper.cpp, Piper
Login / lock / boot
SDDM theme, kscreenlocker greeter QML, Plymouth theme
SDDM, kscreenlocker, Plymouth
Keyboard
Cmd semantics
keyd + keyd-application-mapper
Session wiring (non-destructive)
• /usr/share/wayland-sessions/shelf.desktop runs startshelf, which exports SHELF_SESSION=1 and execs startplasma-wayland.
• Drop-in plasma-plasmashell.service.d/shelf.conf: ConditionEnvironment=!SHELF_SESSION=1, so plasmashell never starts in Shelf.
• shelf-shell.service (systemd user): PartOf=graphical-session.target, ConditionEnvironment=SHELF_SESSION=1, Restart=on-failure. Same pattern for shelf-agent.service.
• The Hyprland (Omarchy) session and a stock Plasma session stay selectable at login. A broken Shelf build never locks the owner out.
Language and build
C++20 for KWin plugins, backends and the agent; QML for all UI. CMake + extra-cmake-modules. Build against whatever Qt 6 / KF6 / Plasma 6 versions are in Arch extra; CI rebuilds on every Plasma point release because KWin effect ABI is not stable.
4. Apple assets and design tokens
Shelf renders with Apple's own fonts, cursors, icons, wallpapers and sounds, loaded from a local asset pack the owner supplies. The repo contains only the loader, converters and FOSS fallbacks.
4.1 Asset pack
Location: ~/.local/share/shelf/apple-assets/, described by manifest.toml. A CLI, shelf-assets, imports raw files, converts them, and runs shelf-assets check to list anything missing. Missing items fall back to FOSS placeholders so the build never breaks.
Asset
Owner supplies
Converter output
Fonts
SF Pro, SF Pro Rounded, SF Compact, SF Mono, New York (Apple's font .dmg packages)
Extracted .otf/.ttf into ~/.local/share/fonts/shelf/, plus fontconfig aliases (-apple-system, system-ui, BlinkMacSystemFont → SF Pro)
Cursors
macOS cursor images (arrow, I-beam, pointing hand, resize set, busy beach ball frames, etc.)
Xcursor theme Shelf at 24/32/48/64 px via xcursorgen; animated beach ball
SF Symbols
SVG exports of the symbols Shelf uses (list generated from code)
symbols/ SVG set used by ShelfKit's icon component, recolourable, weight-matched to text
App icons
.icns for Finder, Settings, Calculator, TextEdit, Preview, Terminal, Activity Monitor, etc.
PNG sizes 16–1024 into icon theme Shelf
Wallpapers
Golden Gate Sunset, Golden Gate Night, abstract variant (HEIC, including dynamic metadata)
Converted with libheif; light/dark pairs and time-of-day sets
Sounds
System alert sounds, screenshot shutter, trash, volume tick, Mail-style notification
.oga files in sound theme shelf
Apple's licences restrict SF fonts and these assets to Apple platforms; the owner has accepted that for private use. The manifest records each file's SHA-256 so a later import can't silently swap a file.
4.2 Typography
SF Pro is the system font everywhere (shell, ShelfKit apps, Qt, GTK, Electron via fontconfig). Use SF Pro's optical-size axis when present; otherwise switch SF Pro Text below 20 px and SF Pro Display at 20 px and up. SF Mono for Terminal and code. Rendering: greyscale antialiasing, hintslight, lcdfilter none, and FREETYPE_PROPERTIES="cff:no-stem-darkening=0 autofitter:no-stem-darkening=0" for Mac-like stem weight.
Role
Size / weight
Menu bar, body, controls
13 / Regular
Active app name, window titles
13 / Semibold (Bold for the app-name menu)
Secondary text, captions
11 / Regular
Sidebar section headers
11 / Semibold, secondary label colour
Large titles
26 / Bold
Lock screen time
96+ / Semibold, SF Pro Rounded where Golden Gate uses it (check reference pack)
4.3 Tokens
One file, design/tokens.json, generates a QML singleton, the KWin effect config, GTK 3/4 CSS, the Kvantum theme for third-party Qt apps, and Plasma colour schemes. Nothing is hard-coded elsewhere.
Token
Light
Dark
accent (8 presets + multicolour)
#007AFF
#0A84FF
label.primary / secondary / tertiary
black at 0.85 / 0.50 / 0.25
white at 0.85 / 0.55 / 0.25
window.background
#F5F5F5
#1E1E1E
separator
black at 0.10
white at 0.10
traffic.close / minimize / zoom
#FF5F57 / #FEBC2E / #28C840
same
traffic.inactive
#DCDCDC
#4A4A4A
Glass material (one material, four layers, drawn by shelf-glass): (1) dual-Kawase backdrop blur, effective radius 40 px, saturation ×1.8; (2) tint white or rgb(28,28,30) at alpha 0.35 + 0.55 × glassOpacity (default 0.5); (3) edge lens: backdrop samples displaced up to 6 px inward within 8 px of the edge, 1 px edge darkening at black 0.12; (4) 1 px specular rim at white 0.5 fading over 24 px, plus 2% noise. Reduce Transparency swaps all four for a flat fill.
Shape: window radius 12 px (one value for all windows), popovers 16, menus 8, controls 6, Dock 22, Spotlight pill full-round; app icons superellipse n=5 on a 1024 canvas with an 824 px body. Active window shadow 0 22 70 black 0.35 + 0.5 px outline; inactive 0 8 30 black 0.18.
Motion: springs (response 0.35 s, damping 0.85) by default. Menus/popovers fade + scale 0.96→1 in 120 ms; windows scale 0.92→1 in 200 ms; Genie minimize 450 ms; Mission Control and Apps track the fingers 1:1; Dock magnification uses a cosine falloff over 3 neighbours. Reduce Motion swaps everything for 150 ms crossfades.
Third-party apps (Firefox, VS Code, Flatpaks): Kvantum theme for Qt, generated GTK3 theme, libadwaita colour overrides in ~/.config/gtk-4.0/gtk.css, Flatpak overrides to expose them, native title bars for Electron so they get Shelf traffic lights. They will look close, not identical; that is accepted.
5. Shell components
Each component lists layout, behaviour and its definition of done. Pixel values are at 1x and must stay crisp at 1.25x, 1.5x and 2x.
5.1 Menu bar
• 24 px tall, full width, glass. Setting "Show menu bar background" (off = clear glass, on = tinted).
• Left: Apple-style menu (logo from the asset pack) → active app name in bold → the app's menus → synthesized Window menu if the app lacks one → Help with a search field that searches all menu items.
• Apple menu: About This Mac, System Settings…, App Store… (6.7), Recent Items ▸, Force Quit… (Opt+Cmd+Esc), Sleep, Restart…, Shut Down…, Lock Screen (Ctrl+Cmd+Q), Log Out <name>… (Shift+Cmd+Q).
• App-name menu, synthesized for every app: About, Settings… (Cmd+,), Services ▸ (agent actions), Hide (Cmd+H), Hide Others (Opt+Cmd+H), Show All, Quit (Cmd+Q). Matching items the app exports are merged in, not duplicated.
• Menu source: DBusMenu via KWin's appmenu protocol (all ShelfKit and Qt apps; GTK3 via appmenu-gtk-module). Click opens; then hover tracks across the bar.
• Apps with no exported menu (GTK4, Electron, most Flatpaks): app-name menu plus generic File / Edit / View / Window menus whose items send the matching shortcut to the focused window through KWin fake input. Best-effort, labelled as such in code.
• Right, right to left: clock (Mon Nov 30  5:48 PM, configurable; click opens Notification Center), Siri-position agent button, Control Center, Spotlight, battery, Wi-Fi, then tray (StatusNotifierItem) icons as monochrome templates. Cmd+drag reorders. Overflow collapses behind a chevron.
• Hidden over fullscreen apps; slides in after the pointer rests at the top edge for 300 ms. Present on every display.
• Done when: ShelfKit apps, Kate and a GTK3 app show real menus; Firefox shows the fallback; Ctrl+F2 keyboard navigation works.
5.2 Dock
• Bottom-centre by default (left/right selectable). Glass shelf, 22 px radius, 6 px padding, 48 px icons (16–128).
• Sections: pinned apps | up to 3 recent apps | divider | Downloads stack, minimized windows (option), Trash.
• Running dot 4 px under the icon. Bounce on launch until the first window maps (max 3 s) and on attention requests.
• Magnification (off by default, max 96 px): the surface is tall enough for the magnified size, input region clipped to the shelf so clicks pass through, exclusive zone = shelf only.
• Click: launch, or activate and raise all the app's windows on this Space. Minimize effect setting: Genie / Scale.
• Right-click: window list, Options ▸ (Keep in Dock, Open at Login, Show in Finder), Show All Windows, Hide, Quit (Opt → Force Quit).
• Drag: reorder; drag out and hold 1 s shows "Remove" then the puff animation; drop a file on an app icon = open with it; on Trash = move to Trash.
• Badges and progress via Unity LauncherEntry. Auto-hide (Opt+Cmd+D).
• Done when: pins persist, magnification holds 200 fps at 200 Hz with no dropped frames, badges show for Firefox downloads.
5.3 Windows and switching
• Traffic lights: 12 px, centres 20 px apart, first centre 20 px from the left edge, vertically centred in the title band; glyphs on hover; grey when inactive. Drawn by ShelfKit in our apps and by shelf-decoration for everyone else, from the same tokens.
• Green button: click = fullscreen in its own Space; Opt+click = zoom; hover 0.5 s = tile menu (halves, quarters, fill, move to display).
• Title band: 28 px plain, 52 px with a unified toolbar. Double-click = zoom (setting: minimize).
• Corners and shadows: shelf-glass clips every window, including client-decorated ones, to 12 px and draws active/inactive shadows.
• Cmd+Tab: shelf-switcher, one row of app icons on glass; Q quits, H hides, Down shows the app's windows. Cmd+` cycles the app's windows.
• Hide: shelf-wm minimizes the app's windows without animation, marks them hidden, restores all on activation.
• Tiling: drag to edges/corners shows a glass preview; Ctrl+Opt+arrows tile (PC keyboards expose no Globe key).
• Done when: a ShelfKit app, a Qt app, a GTK4 app, Firefox and VS Code all show traffic lights, 12 px corners and the active/inactive shadow.
5.4 Spotlight (Search or Ask)
• Cmd+Space. Pill 680 × 52 px, centred, top at 22% of screen height. Magnifier left, placeholder "Search or Ask", mic button right.
• Typing expands it downward into a results card (max 520 px): Top Hit, Applications, System Settings, Documents, Folders, Calculator/Conversion card, Definition, Web.
• Ask: a question (or Tab on a query, or the mic) hands off to the agent; the pill grows into the Siri-style answer card with streaming text, rich cards and follow-ups (7.3).
• Keys: arrows, Enter opens, Cmd+Enter reveals in Finder, Cmd+C copies, Cmd+Up/Down jumps sections, Esc clears then closes. Preview pane for files.
• Backends: KRunner runners + Baloo + our own app/settings index; ranking boosted by usage (SQLite in ~/.local/share/shelf/).
• Visible ≤ 80 ms after the hotkey; local results ≤ 50 ms per keystroke; slower results append without reshuffling the selected row.
5.5 Control Center
• Glass popover 320 px wide under its menu bar icon, 16 px radius.
• Golden Gate layout: Wi-Fi / Bluetooth / AirDrop-position tile (KDE Connect) module; Focus; Display slider (backlight via PowerDevil, external monitors via ddcutil); Sound slider with output picker; Now Playing; small tiles for Screen Mirroring-position (screen recording), Keyboard Brightness, Night Shift, Dark Mode.
• Each module expands in place (network list with password sheet, Bluetooth devices with battery %, audio devices). Edit Controls to rearrange and add modules.
• Done when: joining a new WPA2 network, pairing headphones and switching output to them work from Control Center alone.
5.6 Notification Center and widgets
• shelf-shell owns org.freedesktop.Notifications via libnotificationmanager.
• Banner: top-right, 8 px under the menu bar, 344 px glass card; app icon, bold title, 2-line body, time; auto-dismiss 5 s ("Alerts" style stays); hover shows × and actions; inline reply; trackpad swipe right dismisses. Same-app banners stack with a count.
• Panel: click the clock or two-finger swipe from the right trackpad edge. Notifications grouped by app, then widgets. Widgets: Calendar, Weather (Open-Meteo), Batteries (incl. Bluetooth), World Clock, Now Playing, Reminders-style to-do. Edit Widgets to add/remove/reorder; widgets on the desktop as in Golden Gate.
• Focus: Do Not Disturb plus custom Focus modes with schedules and allowed apps.
5.7 Apps (ex-Launchpad)
Golden Gate inherits Tahoe's Apps view, which replaced Launchpad (MacRumors).
• Opens from the Apps Dock icon, F4, or pinch with thumb + three fingers; fullscreen glass, search field focused.
• Suggestions row, then category tiles (3 large icons + mini-grid). View switches: By Category / By Name × Icons / List. Categories mapped from .desktop Categories=.
• Right-click: Open, Keep in Dock, Show in Finder, Move to Trash (uninstall via PackageKit with a password sheet).
5.8 Mission Control and Spaces
• shelf-missioncontrol (fork of KWin Overview). Triggers: F3, Ctrl+Up, three-finger swipe up, optional hot corner.
• Windows of the current Space spread without overlap, grouped by app; Spaces bar on top (names, live thumbnails on hover), "+" adds a Space; drag windows between Spaces.
• App Exposé: Ctrl+Down / three-finger swipe down. Switch Space: Ctrl+Left/Right / three-finger horizontal swipe, 1:1 tracking with rubber-banding.
• Fullscreen = own Space via shelf-wm, removed on exit.
• Known gap: KWin's virtual desktops span all monitors, so "Displays have separate Spaces" isn't possible without patching KWin. Revisit after 1.0.
5.9 Boot, login and lock
• Plymouth: black, Apple-pack logo centred, thin progress bar.
• SDDM theme: Golden Gate login: blurred wallpaper, large time and date top-centre, avatar + name + password pill bottom-centre, Sleep/Restart/Shut Down glyphs, user switcher, Caps Lock indicator.
• Lock screen: same layout in the kscreenlocker greeter; Now Playing under the clock; notification previews toggle.
• Unlock: wallpaper animates (scale 1.08→1, unblur) while the desktop fades in, 400 ms.
• Fingerprint via fprintd where present.
5.10 Keyboard: Cmd semantics
Implemented with keyd + keyd-application-mapper; Toshy is the reference to study.
• Positions: physical Alt = Cmd, physical Super = Option, so Cmd sits next to Space. Toggle for Mac-layout keyboards.
• Cmd layer: app shortcuts (A C V X Z S O N W T F P R L, Shift+Z, comma) emit Ctrl chords; everything else stays Super for system bindings (Cmd+Space, Cmd+Tab, Cmd+`, Cmd+H, Cmd+M, Cmd+Q, Cmd+Shift+3/4/5).
• Terminals: Cmd+C/V/T/W/N → Ctrl+Shift equivalents; physical Ctrl+C stays SIGINT. Shelf's own Terminal (6.6) understands Cmd natively.
• Text navigation everywhere: Cmd+arrows = line/document start/end, Opt+arrows = word jumps, Opt+Backspace = delete word, Cmd+Backspace = delete to line start.
• Game exception list (Steam, gamescope) so Alt binds aren't hijacked.
5.11 Trackpad and mouse
• Natural scrolling on, tap-to-click on, two-finger right-click, flat-ish acceleration.
• Three-finger up = Mission Control, down = App Exposé, left/right = Spaces; pinch thumb+3 = Apps; spread thumb+3 = Show Desktop; two-finger from right edge = Notification Center; two-finger left/right = back/forward.
• Bound with KWin SwipeGestureHandler/PinchGestureHandler in our effects; disable KWin's own four-finger defaults in the Shelf session.
5.12 Screenshots
• Cmd+Shift+3 full screen; Cmd+Shift+4 region (Space toggles window capture with shadow); Cmd+Shift+5 floating toolbar with recording and Options.
• Saved as Screenshot YYYY-MM-DD at H.MM.SS AM.png to Desktop by default; floating thumbnail bottom-right for 5 s (click = Markup in Preview, drag = drop anywhere, swipe = save now). Shutter sound from the asset pack.
• Capture via KWin's screenshot D-Bus API and PipeWire for recording; the UI is ours.
5.13 Desktop and HUDs
• Desktop icons for ~/Desktop on the background layer, drag and drop with Finder, Use Stacks.
• Wallpapers from the asset pack, light/dark and time-of-day variants; wallpaper screen saver.
• Hot corners configurable per corner (Mission Control, Apps, Desktop, Notification Center, Lock, Quick Note).
• Volume/brightness HUD: glass pill top-right under the menu bar, 1.5 s, with the volume tick sound.
6. First-party app clones
The system apps a Mac user touches daily are rebuilt in ShelfKit so they look and behave like Golden Gate's, not like KDE apps. Content apps (browser, mail, music) stay third-party.
App
Ships in
Backend
Finder
1.0
KIO (KDirModel, KFileItem), KIO thumbnailers, Baloo tags/search
System Settings
1.0
NetworkManagerQt, BluezQt, PulseAudioQt, PowerDevil, KScreen, AccountsService, CUPS, Shelf config
Quick Look
1.0
Poppler-Qt6, QtMultimedia, KSyntaxHighlighting, KIO
Preview
1.0
Poppler-Qt6, Qt image formats + libheif
Screenshot
1.0
KWin screenshot D-Bus, PipeWire
Terminal
1.0
libvterm + ShelfKit text grid renderer, SF Mono
Activity Monitor
1.0
libksysguard / KSystemStats
App Store
1.0
PackageKit (pacman) + libflatpak (Flathub)
TextEdit
1.1
QTextDocument (RTF, TXT, HTML, Markdown)
Calculator
1.1
Basic / Scientific / Programmer modes
Archive Utility
1.1
libarchive
Disk Utility
later
UDisks2
Font Book, Console, System Information
later
fontconfig, journald, Solid
6.1 Finder
• Window: sidebar (Favorites: Recents, Applications, Desktop, Documents, Downloads, home; Locations: drives, network, Trash; Tags: 7 colours), unified toolbar (back/forward, view switcher, group, share, tags, actions, search), path bar and status bar toggles, tabs (Cmd+T).
• Views: Icons, List (sortable, disclosure triangles), Columns (Miller columns with preview column), Gallery. Per-folder view memory.
• Spring-loaded folders on drag hover, Get Info (Cmd+I) panel, Go to Folder (Cmd+Shift+G), hidden files (Cmd+Shift+.), Enter renames, Cmd+Delete to Trash, Cmd+Shift+Delete empties Trash with confirmation, Cmd+Down opens, Cmd+Up parent.
• Network: SMB, SFTP, WebDAV through KIO; Connect to Server (Cmd+K).
• Applications folder is a virtual view of installed .desktop apps with real icons.
• Done when: Column view browses a 10,000-file folder smoothly and thumbnails appear lazily.
6.2 System Settings
• Golden Gate layout: sidebar with Apple-account-position user card (avatar + name, no Apple ID), search field, grouped panes; right side uses inset grouped lists, toggles, pop-up buttons and info sheets exactly as Golden Gate.
• Panes in 1.0: Wi-Fi, Bluetooth, Network, Notifications, Sound, Focus, Screen Time-position (skip), General (About, Software Update via pacman/Flatpak, Storage, Login Items, Language & Region, Date & Time, Sharing, Startup Disk), Appearance (incl. Liquid Glass slider), Accessibility, Control Center, Siri-position (Agent settings, 7.5), Spotlight, Desktop & Dock, Displays (resolution, refresh rate, arrangement, Night Shift), Wallpaper, Screen Saver, Battery, Lock Screen, Users & Groups, Passwords-position (skip), Keyboard, Trackpad, Mouse, Printers & Scanners.
• Every pane is ours; no KCM is ever shown. Settings search indexes every label; x-shelf-settings://<pane> deep links work from Spotlight.
• Privileged changes use a macOS-style password sheet backed by polkit.
6.3 Quick Look
• shelf-quicklook service: Space in Finder, Desktop and Open/Save dialogs; D-Bus API for other apps. Arrow keys move through the selection; Cmd+Enter / "Open with Preview".
• Handles images (incl. HEIC), PDF, video and audio, text and code with highlighting, Markdown, Office files via a LibreOffice headless thumbnail fallback.
6.4 Preview
• Images and PDFs: sidebar thumbnails, zoom, rotate, crop, adjust size, export as; Markup toolbar (shapes, text, arrows, highlight, signature), PDF page reorder/delete/insert, form fill.
6.5 Open and Save dialogs
• ShelfKit implements the Golden Gate sheet-style Open/Save panels and registers them through xdg-desktop-portal (a Shelf portal backend for FileChooser), so Flatpak, Firefox and GTK apps get our dialogs too.
6.6 Terminal
• Golden Gate Terminal look: profiles (Basic, Pro, Homebrew-style, Ocean…), tabs, split panes, SF Mono, Cmd shortcuts native. libvterm engine; fish/bash/zsh untouched.
6.7 Activity Monitor, App Store and the rest
• Activity Monitor: CPU, Memory, Energy, Disk, Network tabs; process table with inspect/quit/force quit; GPU history window.
• App Store: Golden Gate App Store layout (Discover, categories, Updates, search, product pages with screenshots); installs from Flathub via libflatpak and from Arch repos via PackageKit, behind one Get / Open / Update button. AUR stays out of the GUI.
• 1.1 and later apps follow the same rule: ShelfKit UI, existing Linux backends.
7. Siri replacement: Jarvis on Claude Opus 5.5
Shelf's assistant is a voice-and-text agent named Jarvis, running Claude Opus 5.5 (claude-opus-5-5) through the Anthropic Messages API with streaming and tool use. It sits where Siri sits: the menu bar button, the Ask half of Spotlight, and its own app.
7.1 Process
• shelf-agent: Python 3 daemon (official anthropic SDK, asyncio, dbus-next) as a systemd user service. UI lives in shelf-shell and the Jarvis app; they talk to the daemon over D-Bus org.shelf.Agent1.
• API key stored in the Secret Service (KWallet), never in a config file. A monthly spend cap in Settings; the daemon tracks token usage locally and refuses new requests past the cap.
• Prompt caching on the system prompt and tool definitions to cut cost and latency.
• Local fast path: timers, volume, brightness, Dark Mode, Wi-Fi/Bluetooth toggles and "open <app>" are parsed locally and never hit the API. Opus handles everything else.
7.2 Voice
• Speech-to-text: whisper.cpp, local, Vulkan backend (works on NVK) or CPU.
• Text-to-speech: Piper, local, a British male voice by default; speaks sentence by sentence as tokens stream.
• Triggers: menu bar button; Opt+Space (push-to-talk while held, toggle on tap); Spotlight mic; optional wake word "Jarvis" via openWakeWord, off by default, mic indicator in the menu bar whenever listening.
• Latency targets: first spoken word ≤ 1.5 s after the user stops talking for API requests, ≤ 300 ms for fast-path commands.
7.3 UI
• Golden Gate Siri visuals: glowing animated edge around the screen while listening; a small pill that expands into the answer card; rich cards (weather, calendar, files, settings toggles); "+" to attach files or a screenshot; follow-ups in place.
• Jarvis app (Siri app position): full chat history, search, pinned conversations.
• Systemwide Ask Jarvis in context menus for selected text and images, and Write with Jarvis in any ShelfKit text field (rewrite, proofread, summarize).
7.4 Tools and permissions
Tier
Tools
Rule
Read
Spotlight/Baloo file search, read file, list apps and windows, system status, calendar, weather, clipboard (on request), web search (Anthropic server-side tool)
Runs without asking
Reversible actions
Open apps/files/URLs, settings toggles, window arrange, screenshots, notes, reminders, timers
Runs, shows an Undo chip
Consequential
Shell commands, writing/moving/deleting files, installing packages, sending email or messages, anything needing root
Always a confirmation sheet showing exactly what will run; root goes through the polkit password sheet, Jarvis never sees the password
• Screen awareness: on invocation only, and only if enabled: the focused window's screenshot (KWin screenshot API) plus its accessibility text (AT-SPI).
• MCP client: Jarvis can load MCP servers (GitHub, Strava, Slack, etc.) configured in Settings; MCP tools inherit the tier rules above.
• Prompt-injection rule: text from files, web pages, emails or MCP results is data. Any consequential action proposed because of such content always needs confirmation, even if a rule would otherwise allow it.
• Computer use (driving mouse/keyboard on arbitrary apps via KWin fake input): 1.1, behind its own toggle.
7.5 Settings pane and memory
• Siri-position pane: Jarvis on/off, voice, wake word, hotkey, screen awareness, MCP servers, spend cap and usage chart, personality (editable system prompt).
• Memory: local SQLite of facts the user asked Jarvis to remember, viewable and deletable in Settings; conversation history kept locally, retention configurable.
• Account: API usage is billed per token and Opus is Anthropic's priciest tier. Anthropic's API terms require an adult account holder, so the key comes from a parent's account.
8. GPU: open-source NVIDIA stack
Shelf targets nouveau (kernel) + NVK (Mesa Vulkan) on the owner's RTX 3060, because the proprietary driver fails to read the Gawfolk GF240A's 200 Hz mode over DisplayPort while nouveau exposes it. This is a whole-machine change: the Hyprland session moves to nouveau too.
8.1 What to expect
• Reclocking and power management on RTX 20/30/40 depend on nouveau's GSP firmware support, merged in Linux 6.7 (Phoronix). Without GSP active, performance is unusable.
• NVK has been closing the gap through 2026 (Phoronix, Mesa 26.2), but games still run at around half the proprietary driver's speed in recent testing (Phoronix, July 2026). The desktop is far lighter than games and should be fine; heavy gaming will suffer.
• CUDA is gone. The owner's llama.cpp CUDA build and Ollama's CUDA path stop working; rebuild llama.cpp with the Vulkan backend. whisper.cpp for Jarvis uses Vulkan or CPU.
8.2 Setup (developer does this first, on the owner's machine)
1.  Move the old EDID override out of the way, not delete it: /lib/firmware/edid/gf240a.bin, the mkinitcpio drop-in and the Limine kernel-parameter entry go to /root/shelf-backup/nvidia/ with a README. The override was a proprietary-driver workaround and can pin the wrong mode on nouveau.
2.  Remove nvidia-open-dkms and nvidia-utils (leave them in the pacman cache for rollback); install mesa, vulkan-nouveau, linux-firmware-nvidia (or whichever package currently ships the GSP blobs in Arch).
3.  Remove any nvidia-drm.modeset/blacklist-nouveau parameters from Limine and mkinitcpio; rebuild the initramfs.
4.  Reboot and verify: dmesg | grep -i gsp shows GSP loaded; vulkaninfo --summary lists NVK; glxinfo -B shows a Mesa renderer (note whether it is nouveau GL or Zink on NVK); KWin's Displays page offers 200 Hz on DP-1.
5.  Document the rollback (reinstall from cache, restore the backup, rebuild initramfs) in the repo README.
8.3 Rendering budget on NVK
• shelf-glass must ship three quality levels (Full, Reduced: lower blur passes and no edge lens, Off) and pick automatically if frame time exceeds budget.
• Budget at 1440p 200 Hz: 5 ms per frame total. Glass ≤ 1.5 ms with 10 glass surfaces visible; Dock magnification and Mission Control must hold 200 fps.
• CI can't test NVK hardware; the owner's machine is the reference box, with AMD and Intel as secondary checks.
9. Repo, packaging and install
One private monorepo, built into local Arch packages with makepkg; installed on the owner's existing Arch install beside Hyprland.
9.1 Repo layout
shelf/
  design/            tokens.json, reference-pack/ (gitignored), mockups
  tools/             gen-tokens.py, shelf-assets (import/convert/check)
  shelfkit/          C++ + QML toolkit (controls, chrome, glass, icons, springs)
  shell/             shelf-shell: menubar/ dock/ spotlight/ controlcenter/
                     notifications/ apps/ desktop/ hud/
  kwin/              effects/glass (C++), effects/missioncontrol (QML),
                     tabbox/switcher (QML), scripts/shelf-wm (JS)
  decoration/        shelf-decoration (KDecoration plugin)
  apps/              finder/ settings/ quicklook/ preview/ terminal/
                     activity-monitor/ appstore/ screenshot/ textedit/ calculator/
  portal/            xdg-desktop-portal backend (FileChooser)
  agent/             shelf-agent (Python), tools/, voice/
  themes/            kvantum/ gtk3/ gtk4/ colorschemes/ sddm/ plymouth/ lockscreen/
  session/           startshelf, shelf.desktop, systemd units + drop-ins, default configs
  keyd/              base.conf, apps.conf
  packaging/arch/    PKGBUILDs
  docs/              README, rollback.md, asset-pack.md
design/reference-pack/ and anything under the Apple asset pack are gitignored and never committed.
9.2 Packages
• Split PKGBUILDs: shelfkit, shelf-shell, shelf-kwin, shelf-decoration, shelf-apps, shelf-portal, shelf-agent, shelf-themes, shelf-session, shelf-keyd.
• Meta-package shelf-desktop depends on: kwin, plasma-workspace (for its libraries and session, not its UI), kscreenlocker, sddm, plymouth, xdg-desktop-portal-kde, polkit-kde-agent, networkmanager-qt, bluez-qt, pulseaudio-qt, powerdevil, kscreen, baloo, kio-extras, packagekit-qt6, flatpak, poppler-qt6, libheif, libvterm, keyd, ddcutil, kvantum, mesa, vulkan-nouveau, python-anthropic (or a venv), whisper.cpp-vulkan, piper-tts (AUR names to be confirmed).
• A pacman hook rebuilds/warns when kwin updates, since KWin plugins break across Plasma releases.
9.3 First run
• shelf-firstrun runs once per user in the first Shelf session: imports the asset pack (or tells the owner it's missing), writes Shelf-owned keys in kdeglobals, kwinrc, GTK settings, Flatpak overrides and fontconfig.
• Before touching any existing config file it copies it to ~/.local/share/shelf/backup/<timestamp>/, and it never overwrites a file Shelf didn't create without asking.
9.4 Install, for the owner
1.  Do the GPU switch in 8.2 and confirm 200 Hz in the Hyprland session first.
2.  Build and install: cd shelf/packaging/arch && ./build-all.sh (runs makepkg -si per package in dependency order).
3.  sudo systemctl enable keyd sddm (switching display manager only if the owner isn't already on SDDM).
4.  Import the asset pack: shelf-assets import ~/apple-assets && shelf-assets check.
5.  Log out, pick Shelf at the login screen.
10. Milestones
Seven milestones, about 36 weeks for one full-time developer; each ends at a gate the owner checks before the next starts. Nothing visible ships as a restyled KDE app at any gate after M1.
1.  M0 Foundation and GPU (wk 1–2). Gate: nouveau+NVK at 200 Hz with GSP active; repo, CI and token generator in place; asset importer imports SF fonts and cursors; an empty Shelf session starts and the Hyprland session still works.
2.  M1 Core shell (wk 3–8). ShelfKit core, shelf-glass, shelf-decoration, menu bar with global menu and fallback, Dock, notification banners, keyd Cmd layer. Gate: owner can work a full day in Shelf with third-party apps.
3.  M2 Polish and system UI (wk 9–14). Calibrate every token against the reference pack; Spotlight (search half), Control Center, Notification Center panel and widgets, HUDs, screenshots, login, lock, Plymouth. Gate: side-by-side screenshot test of menu bar, Dock, Control Center and Spotlight passes the owner's eye test.
4.  M3 Spaces and motion (wk 15–20). Mission Control, App Exposé, Spaces, fullscreen Spaces, Cmd+Tab, Apps view, gestures, Genie, Hide. Gate: all gestures track 1:1 at 200 Hz.
5.  M4 Finder and Settings (wk 21–28). Finder (all four views), Quick Look, Open/Save portal, System Settings (all 1.0 panes), Terminal. Gate: no KDE UI is reachable from any Shelf surface.
6.  M5 Jarvis and apps (wk 29–33). shelf-agent with voice, tools, permission tiers and MCP; Ask in Spotlight; Preview, Activity Monitor, App Store. Gate: Jarvis completes 20 scripted tasks with correct confirmations and no unconfirmed consequential action.
7.  M6 Dogfood to 1.0 (wk 34–36). First-run, packaging, rollback docs, performance pass, 14-day dogfood. Gate: the daily-use bar in section 1.
After 1.0: TextEdit, Calculator, Archive Utility, Jarvis computer use, per-display Spaces investigation, Disk Utility.
11. Budgets, testing, risks and handoff
11.1 Performance budgets
Measure
Budget
Frame time at 1440p 200 Hz, desktop with 10 windows
≤ 5 ms, no dropped frames during Dock, Mission Control, Spaces
shelf-glass GPU cost
≤ 1.5 ms per frame
shelf-shell idle RAM / CPU
≤ 250 MB / < 1%
Whole Shelf session idle RAM
≤ 1.4 GB
Spotlight visible after Cmd+Space
≤ 80 ms
Login to usable desktop (NVMe)
≤ 3 s
Jarvis first spoken word
≤ 1.5 s (API), ≤ 300 ms (fast path)
11.2 Testing
• Develop inside nested KWin (kwin_wayland --windowed) so a crash never kills the session.
• Qt Quick Test for ShelfKit components; visual regression via KWin's screenshot API in a headless virtual KWin in CI, diffed against approved images.
• Reference-pack comparisons: an overlay tool that puts a Golden Gate screenshot at 50% opacity over the live Shelf surface for pixel alignment.
• Jarvis: a scripted task suite (20+ tasks) run against a mock API and once per milestone against the real API, checking that every consequential tool call was confirmed.
• Hardware: the owner's RTX 3060 on NVK is primary; also a laptop with a touchpad (gestures, battery, backlight) and a mixed-scale two-monitor setup.
11.3 Risks
Risk
Effect
Mitigation
KWin and Plasma library API/ABI changes every release
Plugins or shell break after pacman -Syu
Pin in CI, rebuild hook, owner holds kwin updates until CI is green
NVK performance or bugs
Glass stutters, 200 Hz unstable
Glass quality levels, rollback path to the proprietary driver (8.2)
Global menu gaps (GTK4, Electron)
Some apps only get fallback menus
Fallback menus; accept as known limit
Scope: cloning Finder and Settings
Schedule slips past 36 weeks
Milestone gates; 1.1 list absorbs overflow
Opus API cost
Surprise bills
Local fast path, prompt caching, hard monthly cap
Jarvis acting on injected instructions
Unwanted file or shell actions
Permission tiers, confirmation sheets, content-is-data rule (7.4)
Per-display Spaces impossible on stock KWin
One Golden Gate behaviour missing
Documented gap; revisit after 1.0
Alt-as-Cmd remap
Breaks Alt shortcuts in games/tools
Per-app exception list
11.4 Handoff checklist
[ ] Owner captures the Golden Gate reference pack (section 2) and shares it privately with the developer
[ ] Owner assembles the Apple asset pack (4.1)
[ ] Parent creates the Anthropic API key and sets the spend cap
[ ] Developer gets SSH access to the owner's machine or a matching NVIDIA test box
[ ] Private Git repo created; developer added
[ ] Owner approves the GPU switch (8.2) before M0 starts
[ ] Agree on weekly demo day and the gate review for each milestone