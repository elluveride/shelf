# Shelf Desktop — MVP Spec

A from-scratch reimplementation of the macOS 27 Golden Gate desktop for Arch Linux. Private today; the owner plans to release it as free software once it is ready (10.1). Updated to match the build as of 26 Dec 2026; section 12 defines what “indistinguishable” means and how it is tested.

Nov 30, 2026 · @Tanner Campbell

## 0. Status as of 26 Dec 2026

One month in, the code for M0–M6 is largely built on branch `gg-spec2` and the 14-day dogfood is running (2 of 14 days). What remains is mostly owner-gated: real hardware, sudo, accounts and decisions. This summarises the spec-status audit at commit 4059de2, file `IDEA.md` (this spec’s copy in the repo).

| Gate | Status | What is left |
| --- | --- | --- |
| M0 Foundation and GPU | Partial | 200 Hz on NVK works, but KWin runs legacy (non-atomic) modesetting until `nouveau.atomic=1` is tried as a second boot entry; CI written, never run; Hyprland session no longer installed, so confirm a fallback session exists |
| M1 Core shell | Partial | Owner’s full working day; Cmd+C in terminals and browser exceptions tried with the real keyd |
| M2 Polish and system UI | Partial | Owner’s side-by-side eye test; dark reference stills of Control Center and banners missing |
| M3 Spaces and motion | Partial | Needs a real touchpad for the 1:1 gesture check |
| M4 Finder and Settings | Partial | KWallet prompt is the last KDE window (fixed by installing kwallet-pam); adding users and passwords need a polkit flow; Startup Disk is display-only |
| M5 Jarvis and apps | Done in mock only | Never run against the real model; voice packages not installed; App Store needs PackageKit |
| M6 Dogfood to 1.0 | Running | **Sleep hangs** (one real attempt, never reached S3): fix before the 14-day count means anything; login 2.9–3.1 s vs the 3 s budget |

### Changes from the original plan

| Planned | Built instead | Why |
| --- | --- | --- |
| Cmd+Tab as a KWin TabBox | Shell surface (`shell/switcher`) | Same behaviour, shares ShelfKit |
| `shelf-wm` KWin script | WindowTracker in the shell + `shelf-glass` + Mission Control | Fewer moving parts |
| KRunner, `libtaskmanager`, `libnotificationmanager` | Shelf’s own app, window and notification backends | Full control of ranking and behaviour |
| Terminal on libvterm | konsolepart | No gain from rewriting the engine |
| Jarvis on the `anthropic` SDK with an API key | Standard-library HTTPS; default sign-in is a Claude plan through the official CLI; API key optional | No adult-held API key needed for the default path |
| `shelf-firstrun` writes settings | Reports only; a Setup Assistant asks | Never changes a file without the owner’s yes |
| Per-display Spaces impossible | Done (KWin 6.8 made it possible) | — |
| TextEdit, Calculator, Archive Utility in 1.1 | Shipped early, plus Calculator Convert | — |
| No Music app | Music: Apple Music–style app on YouTube Music (6.8) | Owner request |
| Shell memory budget as RSS | PSS (proposed; owner accepts) | RSS counts library and font pages KWin already holds |
| Running Mac apps was a non-goal | Goal after 1.0 (6.9) | Owner request, 29 Dec: [Reef](https://cutefish.org/reef/) shows it can be done |
| AirDrop tile | Dropped | Continuity is a non-goal. The wallpaper screen saver, first dropped too, is back (12.6, docs/screen-saver.md) |

## 1. Summary and scope

Shelf is a from-scratch Linux reimplementation of the macOS 27 Golden Gate desktop: its shell, its first-party system apps, its look and its muscle memory. It runs on Arch with an Apple asset pack the owner supplies locally. Estimate: 6–9 months for one experienced Qt/C++ developer to a daily-drivable 1.0.

**What "being Golden Gate" means here.** Shelf is a clone, not macOS: its own shell and apps never contain macOS code. (Unmodified Mac apps running on Linux, once ruled out here, are now a goal: 6.9.) The bar is: everything the user sees, clicks, types or hears is Golden Gate's, with Apple's real fonts, cursors, icons, wallpapers and sounds. Nothing visible may be a restyled KDE or GNOME app. KDE Frameworks and Plasma services are used only as invisible plumbing (networking, audio, Bluetooth, power, displays).

**Private until it is ready.** This repository stays private: its history holds Apple's files. The owner plans to publish Shelf as free software later, from a new repository without them (10.1, 6). Apple assets are loaded from a local folder (4.1) and never committed to the repo, so the repo itself stays clean if it is ever shared with a second developer.

### Goals

- A side-by-side screenshot of Shelf and Golden Gate is indistinguishable at a glance, in light and dark mode.
- Every system surface uses Apple's names and layout: Apple-style menu, Finder, Spotlight, Control Center, Notification Center, Apps, Mission Control, System Settings.
- macOS muscle memory works unchanged: Cmd shortcuts, trackpad gestures, Cmd+Space, Cmd+Tab, Cmd+Q, Cmd+Shift+4.
- A Jarvis-style assistant on Claude Opus 5.5 replaces Siri and can operate the desktop (7).
- Runs at the monitor's native refresh (200 Hz on the owner's Gawfolk GF240A) on the open-source NVIDIA stack (8).
- Survives a routine `pacman -Syu` without breaking; a stock Plasma fallback session and shelf-update --rollback keep working beside it.

### Non-goals

- iCloud, iMessage, FaceTime and Apple's own AirDrop and Continuity. (Shelf's own link to an Android phone is a goal since 30 Dec 2026; see 10.1.) (Running Mac apps was on this list until 29 Dec 2026; see 6.9.)
- Cloning content apps (Safari, Mail, Photos, Messages). Music is the one exception (6.8). Firefox, Thunderbird and similar run as normal apps with Shelf window chrome.
- X11. Wayland only.

### Daily-use acceptance bar

1.0 is done when the owner uses Shelf as the only desktop for 14 consecutive days with zero shell crashes, and Wi-Fi, Bluetooth, audio switching, multi-monitor hotplug, sleep/resume, lock, notifications, screenshots, app install, Flatpak apps and 200 Hz output all work.

## 2. Design target: Golden Gate specifically

Golden Gate (macOS 27, released 14 Sep 2026) keeps Tahoe's Liquid Glass but makes it calmer and more legible. Where Golden Gate and Tahoe differ, match Golden Gate. Sources: [MacRumors roundup](https://www.macrumors.com/roundup/macos-27/), [MacRumors WWDC announcement](https://macrumors.com/2026/06/08/apple-announces-macos-golden-gate), [Macworld Golden Gate vs Tahoe](https://www.macworld.com/article/3159860/macos-golden-gate-vs-macos-tahoe-whats-new.html).

| Area | Golden Gate behaviour | What Shelf must do |
| --- | --- | --- |
| Glass material | Less see-through than Tahoe; busy backgrounds diffused more; darker edges and brighter specular highlights | Glass shader with high blur, saturation boost, edge darkening and top-edge highlight (4.3) |
| Transparency control | Liquid Glass slider in Settings > Appearance, clear to tinted | One `glassOpacity` value (0–1) driving every glass surface live |
| Window corners | One radius for all windows, much less rounded than Tahoe | One radius token; compositor clips every window to it |
| Window shadows | Active window easier to spot | Distinct active vs inactive shadow presets |
| Toolbars | Unified toolbar band at the top of every app | All Shelf apps use one toolbar component; third-party windows get a matching title band |
| Sidebars | Edge-to-edge, not floating, no extra shadow; icons coloured again | Shared sidebar component, full height, coloured SF Symbols-style icons |
| Menus | Icons only on some common actions | Menu items text-only except an allowlist |
| Spotlight | Cmd+Space opens "Search or Ask": a pill that expands into results with rich cards | Pill that grows into results; Ask half driven by the Opus agent (7) |
| Apps (ex-Launchpad) | Category tiles or name list, icons or list view, Suggestions row | Same view (5.8) |
| Wallpapers | Animate on unlock; usable as screen saver | Unlock zoom/unblur animation; wallpaper screen saver |
| HDR | UI uses HDR for depth | Stretch: brighter highlights when KWin HDR is on |

**Reference capture is a hard prerequisite.** Before M2, the owner provides a reference pack: Golden Gate screenshots at 1x and 2x, light and dark, of every surface in sections 5 and 6, plus short screen recordings of each animation. All pixel values in this spec are starting points to be measured against that pack.

## 3. Architecture

Decision: stock KWin (Wayland) as compositor, Plasma 6 background services as hidden plumbing, and everything visible written by us in Qt 6 / QML on a shared UI toolkit called **ShelfKit** (our AppKit). No Plasma UI is ever shown in a Shelf session.

### Why this stack

- **The global menu bar is the hardest macOS trait on Linux.** KWin is the only Wayland compositor with a working global-menu pipeline (appmenu protocol + DBusMenu). Hyprland, Sway and GNOME have none.
- **KWin's effects API** gives glass, corner clipping, shadows, Mission Control, Spaces and touchpad gestures without forking the compositor, so Arch updates don't strand us.
- **Plasma's services are libraries we can call without showing any Plasma UI**: NetworkManagerQt, BluezQt, PulseAudioQt, PowerDevil, KScreen, `libtaskmanager`, `libnotificationmanager`, KRunner, Baloo, KIO, polkit-kde-agent. Rewriting these is where hobby desktops die.
- **Rejected:** Hyprland (no server-side decorations, no global menu, plugin API breaks every release); GNOME/Mutter (extensions break every cycle, no global menu); writing our own compositor (years of work before the first useful screenshot).

### Components

| Component | What it is (as built) | Built on |
| --- | --- | --- |
| ShelfKit | Shared QML + C++ toolkit: window chrome, toolbar, sidebar, controls, popovers, sheets, lists, SF Symbols icon component, glass, springs, `KeyboardAccess` for every clickable control | Qt Quick, Qt Quick Controls (custom style) |
| `shelf-shell` | One process: menu bar, Dock, Spotlight, Control Center, Notification Center, Apps, Cmd+Tab switcher, HUDs, desktop icons, screenshot UI; each a layer-shell surface | ShelfKit, LayerShellQt, Shelf’s own app/window/notification backends, NetworkManagerQt, BluezQt, PulseAudioQt, MPRIS, Baloo |
| `shelf-glass` | C++ KWin effect: glass, corner clipping, shadows, unlock animation, full-screen menu bar reveal, tile menu, hot corners, shell gestures | KWin effects API |
| `shelf-decoration` | C++ KDecoration plugin: traffic lights and title band for third-party windows | KDecoration API |
| `shelf-missioncontrol` | KWin QML effect: Mission Control, App Exposé, Spaces, per-display Spaces, full-screen Spaces | Fork of KWin Overview |
| `windowmotion` | KWin effect: window open/close/minimize motion matched to Golden Gate recordings | KWin effects API |
| First-party apps | Finder, System Settings, Quick Look, Preview, Activity Monitor, TextEdit, Calculator, Terminal, Screenshot, Archive Utility, App Store, Music (section 6) | ShelfKit / Qt Widgets, KIO, Poppler, qpdf, konsolepart |
| `xdg-desktop-portal-shelf` | Open/Save panels for every app, Flatpaks included | xdg-desktop-portal |
| `shelf-polkit-agent`, `shelf-net-agent` | Password sheets and Wi-Fi secrets in Shelf’s look | polkit, NetworkManager |
| `shelf-agent` | Jarvis daemon (section 7) | Python standard library, D-Bus |
| Login / lock / boot | SDDM theme, kscreenlocker greeter QML, Plymouth theme | SDDM, kscreenlocker, Plymouth |
| Keyboard | Cmd semantics | keyd + keyd-application-mapper |
| Dev tools | `shelf-overlay` (still over live surface), `budgets.sh`, `motion-check.py`, `day-e2e.py`, `a11y-audit.py`, `soak.sh` | nested KWin harness |

### Session wiring (non-destructive)

- `/usr/share/wayland-sessions/shelf.desktop` runs `startshelf`, which exports `SHELF_SESSION=1` and execs `startplasma-wayland`.
- Drop-in `plasma-plasmashell.service.d/shelf.conf`: `ConditionEnvironment=!SHELF_SESSION=1`, so plasmashell never starts in Shelf.
- `shelf-shell.service` (systemd user): `PartOf=graphical-session.target`, `ConditionEnvironment=SHELF_SESSION=1`, `Restart=on-failure`. Same pattern for `shelf-agent.service`.
- The Hyprland (Omarchy) session and a stock Plasma session stay selectable at login. A broken Shelf build never locks the owner out.

### Language and build

C++20 for KWin plugins, backends and the agent; QML for all UI. CMake + extra-cmake-modules. Build against whatever Qt 6 / KF6 / Plasma 6 versions are in Arch `extra`; CI rebuilds on every Plasma point release because KWin effect ABI is not stable.

## 4. Apple assets and design tokens

Shelf renders with Apple's own fonts, cursors, icons, wallpapers and sounds, loaded from a local asset pack the owner supplies. The repo contains only the loader, converters and FOSS fallbacks.

### 4.1 Asset pack

Location: `~/.local/share/shelf/apple-assets/`, described by `manifest.toml`. A CLI, `shelf-assets`, imports raw files, converts them, and runs `shelf-assets check` to list anything missing. Missing items fall back to FOSS placeholders so the build never breaks.

| Asset | Owner supplies | Converter output |
| --- | --- | --- |
| Fonts | SF Pro, SF Pro Rounded, SF Compact, SF Mono, New York (Apple's font `.dmg` packages) | Extracted `.otf`/`.ttf` into `~/.local/share/fonts/shelf/`, plus fontconfig aliases (`-apple-system`, `system-ui`, `BlinkMacSystemFont` → SF Pro) |
| Cursors | macOS cursor images (arrow, I-beam, pointing hand, resize set, busy beach ball frames, etc.) | Xcursor theme `Shelf` at 24/32/48/64 px via `xcursorgen`; animated beach ball |
| SF Symbols | SVG exports of the symbols Shelf uses (list generated from code) | `symbols/` SVG set used by ShelfKit's icon component, recolourable, weight-matched to text |
| App icons | `.icns` for Finder, Settings, Calculator, TextEdit, Preview, Terminal, Activity Monitor, etc. | PNG sizes 16–1024 into icon theme `Shelf` |
| Wallpapers | Golden Gate Sunset, Golden Gate Night, abstract variant (HEIC, including dynamic metadata) | Converted with libheif; light/dark pairs and time-of-day sets |
| Sounds | System alert sounds, screenshot shutter, trash, volume tick, Mail-style notification | `.oga` files in sound theme `shelf` |

Apple's licences restrict SF fonts and these assets to Apple platforms; the owner has accepted that for private use; none of it can go into a free release (10.1). The manifest records each file's SHA-256 so a later import can't silently swap a file. Asset folders and Apple reference stills must be untracked in git (git rm --cached keeps them on disk); written measurements from the stills may stay. CI fails if any Apple file reappears. As of 26 Dec some asset folders are tracked, which is a bug to fix before CI is switched on.

### 4.2 Typography

SF Pro is the system font everywhere (shell, ShelfKit apps, Qt, GTK, Electron via fontconfig). Use SF Pro's optical-size axis when present; otherwise switch SF Pro Text below 20 px and SF Pro Display at 20 px and up. SF Mono for Terminal and code. Rendering: greyscale antialiasing, `hintslight`, `lcdfilter none`, and `FREETYPE_PROPERTIES="cff:no-stem-darkening=0 autofitter:no-stem-darkening=0"` for Mac-like stem weight.

| Role | Size / weight |
| --- | --- |
| Menu bar, body, controls | 13 / Regular |
| Active app name, window titles | 13 / Semibold (Bold for the app-name menu) |
| Secondary text, captions | 11 / Regular |
| Sidebar section headers | 11 / Semibold, secondary label colour |
| Large titles | 26 / Bold |
| Lock screen time | 96+ / Semibold, SF Pro Rounded where Golden Gate uses it (check reference pack) |

### 4.3 Tokens

One file, `design/tokens.json`, generates a QML singleton, the KWin effect config, GTK 3/4 CSS, the Kvantum theme for third-party Qt apps, and Plasma colour schemes. Nothing is hard-coded elsewhere.

| Token | Light | Dark |
| --- | --- | --- |
| `accent` (8 presets + multicolour) | #007AFF | #0A84FF |
| `label.primary` / `secondary` / `tertiary` | black at 0.85 / 0.50 / 0.25 | white at 0.85 / 0.55 / 0.25 |
| `window.background` | #F5F5F5 | #1E1E1E |
| `separator` | black at 0.10 | white at 0.10 |
| `traffic.close` / `minimize` / `zoom` | #FF5F57 / #FEBC2E / #28C840 | same |
| `traffic.inactive` | #DCDCDC | #4A4A4A |

**Glass material** (one material, four layers, drawn by `shelf-glass`): (1) dual-Kawase backdrop blur, effective radius 40 px, saturation ×1.8; (2) tint white or rgb(28,28,30) at alpha `0.35 + 0.55 × glassOpacity` (default 0.5); (3) edge lens: backdrop samples displaced up to 6 px inward within 8 px of the edge, 1 px edge darkening at black 0.12; (4) 1 px specular rim at white 0.5 fading over 24 px, plus 2% noise. Reduce Transparency swaps all four for a flat fill.

**Shape:** window radius 12 px (one value for all windows), popovers 16, menus 8, controls 6, Dock 22, Spotlight pill full-round; app icons superellipse n=5 on a 1024 canvas with an 824 px body. Active window shadow 0 22 70 black 0.35 + 0.5 px outline; inactive 0 8 30 black 0.18.

**Motion:** springs (response 0.35 s, damping 0.85) by default. Menus/popovers fade + scale 0.96→1 in 120 ms; windows scale 0.92→1 in 200 ms; Genie minimize 450 ms; Mission Control and Apps track the fingers 1:1; Dock magnification uses a cosine falloff over 3 neighbours. Reduce Motion swaps everything for 150 ms crossfades.

**Third-party apps** (Firefox, VS Code, Flatpaks): Kvantum theme for Qt, generated GTK3 theme, libadwaita colour overrides in `~/.config/gtk-4.0/gtk.css`, Flatpak overrides to expose them, native title bars for Electron so they get Shelf traffic lights. They will look close, not identical; that is accepted.

## 5. Shell components

Each component lists layout, behaviour and its definition of done. Pixel values are at 1x and must stay crisp at 1.25x, 1.5x and 2x.

### 5.1 Menu bar

- 24 px tall, full width, glass. Setting "Show menu bar background" (off = clear glass, on = tinted).
- **Left:** Apple-style menu (logo from the asset pack) → active app name in bold → the app's menus → synthesized Window menu if the app lacks one → Help with a search field that searches all menu items.
- **Apple menu:** About This Mac, System Settings…, App Store… (6.7), Recent Items ▸, Force Quit… (Opt+Cmd+Esc), Sleep, Restart…, Shut Down…, Lock Screen (Ctrl+Cmd+Q), Log Out \<name>… (Shift+Cmd+Q).
- **App-name menu, synthesized for every app:** About, Settings… (Cmd+,), Services ▸ (agent actions), Hide (Cmd+H), Hide Others (Opt+Cmd+H), Show All, Quit (Cmd+Q). Matching items the app exports are merged in, not duplicated.
- **Menu source:** DBusMenu via KWin's appmenu protocol (all ShelfKit and Qt apps; GTK3 via `appmenu-gtk-module`). Click opens; then hover tracks across the bar.
- **Apps with no exported menu** (GTK4, Electron, most Flatpaks): app-name menu plus generic File / Edit / View / Window menus whose items send the matching shortcut to the focused window through KWin fake input. Best-effort, labelled as such in code.
- **Right, right to left:** clock (`Mon Nov 30  5:48 PM`, configurable; click opens Notification Center), Siri-position agent button, Control Center, Spotlight, battery, Wi-Fi, then tray (StatusNotifierItem) icons as monochrome templates. Cmd+drag reorders. Overflow collapses behind a chevron.
- Hidden over fullscreen apps; slides in after the pointer rests at the top edge for 300 ms. Present on every display. With "Automatically hide and show the menu bar: Never" it stays and fullscreen apps fill the rest, without the Dock (owner, 30 Dec 2026: that is how he wants it).
- **Done when:** ShelfKit apps, Kate and a GTK3 app show real menus; Firefox shows the fallback; Ctrl+F2 keyboard navigation works.

### 5.2 Dock

- Bottom-centre by default (left/right selectable). Glass shelf, 22 px radius, 6 px padding, 48 px icons (16–128).
- **Sections:** pinned apps | up to 3 recent apps | divider | Downloads stack, minimized windows (option), Trash.
- Running dot 4 px under the icon. Bounce on launch until the first window maps (max 3 s) and on attention requests.
- **Magnification** (off by default, max 96 px): the surface is tall enough for the magnified size, input region clipped to the shelf so clicks pass through, exclusive zone = shelf only.
- **Click:** launch, or activate and raise all the app's windows on this Space. Minimize effect setting: Genie / Scale.
- **Right-click:** window list, Options ▸ (Keep in Dock, Open at Login, Show in Finder), Show All Windows, Hide, Quit (Opt → Force Quit).
- **Drag:** reorder; drag out and hold 1 s shows "Remove" then the puff animation; drop a file on an app icon = open with it; on Trash = move to Trash.
- Badges and progress via Unity LauncherEntry. Auto-hide (Opt+Cmd+D).
- **Done when:** pins persist, magnification holds 200 fps at 200 Hz with no dropped frames, badges show for Firefox downloads.

### 5.3 Windows and switching

- **Traffic lights:** 12 px, centres 20 px apart, first centre 20 px from the left edge, vertically centred in the title band; glyphs on hover; grey when inactive. Drawn by ShelfKit in our apps and by `shelf-decoration` for everyone else, from the same tokens.
- **Green button:** click = fullscreen in its own Space; Opt+click = zoom; hover 0.5 s = tile menu (halves, quarters, fill, move to display).
- **Title band:** 28 px plain, 52 px with a unified toolbar. Double-click = zoom (setting: minimize).
- **Corners and shadows:** `shelf-glass` clips every window, including client-decorated ones, to 12 px and draws active/inactive shadows.
- **Cmd+Tab:** `shelf-switcher`, one row of app icons on glass; Q quits, H hides, Down shows the app's windows. **Cmd+\`** cycles the app's windows.
- **Hide:** `shelf-wm` minimizes the app's windows without animation, marks them hidden, restores all on activation.
- **Tiling:** drag to edges/corners shows a glass preview; Ctrl+Opt+arrows tile (PC keyboards expose no Globe key).
- **Done when:** a ShelfKit app, a Qt app, a GTK4 app, Firefox and VS Code all show traffic lights, 12 px corners and the active/inactive shadow.

### 5.4 Spotlight (Search or Ask)

- Cmd+Space. Pill 680 × 52 px, centred, top at 22% of screen height. Magnifier left, placeholder "Search or Ask", mic button right.
- Typing expands it downward into a results card (max 520 px): Top Hit, Applications, System Settings, Documents, Folders, Calculator/Conversion card, Definition, Web.
- **Ask:** a question (or Tab on a query, or the mic) hands off to the agent; the pill grows into the Siri-style answer card with streaming text, rich cards and follow-ups (7.3).
- Keys: arrows, Enter opens, Cmd+Enter reveals in Finder, Cmd+C copies, Cmd+Up/Down jumps sections, Esc clears then closes. Preview pane for files.
- Backends: KRunner runners + Baloo + our own app/settings index; ranking boosted by usage (SQLite in `~/.local/share/shelf/`).
- Visible ≤ 80 ms after the hotkey; local results ≤ 50 ms per keystroke; slower results append without reshuffling the selected row.

### 5.5 Control Center

- Glass popover 320 px wide under its menu bar icon, 16 px radius.
- **Golden Gate layout:** Wi-Fi / Bluetooth / AirDrop-position tile (KDE Connect) module; Focus; Display slider (backlight via PowerDevil, external monitors via `ddcutil`); Sound slider with output picker; Now Playing; small tiles for Screen Mirroring-position (screen recording), Keyboard Brightness, Night Shift, Dark Mode.
- Each module expands in place (network list with password sheet, Bluetooth devices with battery %, audio devices). Edit Controls to rearrange and add modules.
- **Done when:** joining a new WPA2 network, pairing headphones and switching output to them work from Control Center alone.

### 5.6 Notification Center and widgets

- `shelf-shell` owns `org.freedesktop.Notifications` via `libnotificationmanager`.
- **Banner:** top-right, 8 px under the menu bar, 344 px glass card; app icon, bold title, 2-line body, time; auto-dismiss 5 s ("Alerts" style stays); hover shows × and actions; inline reply; trackpad swipe right dismisses. Same-app banners stack with a count.
- **Panel:** click the clock or two-finger swipe from the right trackpad edge. Notifications grouped by app, then widgets. Widgets: Calendar, Weather (Open-Meteo), Batteries (incl. Bluetooth), World Clock, Now Playing, Reminders-style to-do. Edit Widgets to add/remove/reorder; widgets on the desktop as in Golden Gate.
- **Focus:** Do Not Disturb plus custom Focus modes with schedules and allowed apps.

### 5.7 Apps (ex-Launchpad)

Golden Gate inherits Tahoe's Apps view, which replaced Launchpad ([MacRumors](https://www.macrumors.com/2025/06/09/macos-tahoe-launchpad-app-library/)).

- Opens from the Apps Dock icon, F4, or pinch with thumb + three fingers; fullscreen glass, search field focused.
- Suggestions row, then category tiles (3 large icons + mini-grid). View switches: By Category / By Name × Icons / List. Categories mapped from `.desktop` `Categories=`.
- Right-click: Open, Keep in Dock, Show in Finder, Move to Trash (uninstall via PackageKit with a password sheet).

### 5.8 Mission Control and Spaces

- `shelf-missioncontrol` (fork of KWin Overview). Triggers: F3, Ctrl+Up, three-finger swipe up, optional hot corner.
- Windows of the current Space spread without overlap, grouped by app; Spaces bar on top (names, live thumbnails on hover), "+" adds a Space; drag windows between Spaces.
- **App Exposé:** Ctrl+Down / three-finger swipe down. **Switch Space:** Ctrl+Left/Right / three-finger horizontal swipe, 1:1 tracking with rubber-banding.
- **Fullscreen = own Space** via `shelf-wm`, removed on exit.
- **Per-display Spaces:** "Displays have separate Spaces" works since KWin 6.8, set in session/xdg/kwinrc.

### 5.9 Boot, login and lock

- **Plymouth:** black, Apple-pack logo centred, thin progress bar.
- **SDDM theme:** Golden Gate login: blurred wallpaper, large time and date top-centre, avatar + name + password pill bottom-centre, Sleep/Restart/Shut Down glyphs, user switcher, Caps Lock indicator.
- **Lock screen:** same layout in the kscreenlocker greeter; Now Playing under the clock; notification previews toggle.
- **Unlock:** wallpaper animates (scale 1.08→1, unblur) while the desktop fades in, 400 ms.
- Fingerprint via fprintd where present.

### 5.10 Keyboard: Cmd semantics

Implemented with `keyd` + `keyd-application-mapper`; Toshy is the reference to study.

- **Positions:** physical Alt = Cmd, physical Super = Option, so Cmd sits next to Space. Toggle for Mac-layout keyboards.
- **Cmd layer:** app shortcuts (A C V X Z S O N W T F P R L, Shift+Z, comma) emit Ctrl chords; everything else stays Super for system bindings (Cmd+Space, Cmd+Tab, Cmd+\`, Cmd+H, Cmd+M, Cmd+Q, Cmd+Shift+3/4/5).
- **Terminals:** Cmd+C/V/T/W/N → Ctrl+Shift equivalents; physical Ctrl+C stays SIGINT. Shelf's own Terminal (6.6) understands Cmd natively.
- **Text navigation everywhere:** Cmd+arrows = line/document start/end, Opt+arrows = word jumps, Opt+Backspace = delete word, Cmd+Backspace = delete to line start.
- Game exception list (Steam, gamescope) so Alt binds aren't hijacked.

### 5.11 Trackpad and mouse

- Natural scrolling on, tap-to-click on, two-finger right-click, flat-ish acceleration.
- Three-finger up = Mission Control, down = App Exposé, left/right = Spaces; pinch thumb+3 = Apps; spread thumb+3 = Show Desktop; two-finger from right edge = Notification Center; two-finger left/right = back/forward.
- Bound with KWin `SwipeGestureHandler`/`PinchGestureHandler` in our effects; disable KWin's own four-finger defaults in the Shelf session.

### 5.12 Screenshots

- Cmd+Shift+3 full screen; Cmd+Shift+4 region (Space toggles window capture with shadow); Cmd+Shift+5 floating toolbar with recording and Options.
- Saved as `Screenshot YYYY-MM-DD at H.MM.SS AM.png` to Desktop by default; floating thumbnail bottom-right for 5 s (click = Markup in Preview, drag = drop anywhere, swipe = save now). Shutter sound from the asset pack.
- Capture via KWin's screenshot D-Bus API and PipeWire for recording; the UI is ours.

### 5.13 Desktop and HUDs

- Desktop icons for `~/Desktop` on the background layer, drag and drop with Finder, Use Stacks.
- Wallpapers from the asset pack, light/dark and time-of-day variants; wallpaper screen saver.
- Hot corners configurable per corner (Mission Control, Apps, Desktop, Notification Center, Lock, Quick Note).
- Volume/brightness HUD: glass pill top-right under the menu bar, 1.5 s, with the volume tick sound.

## 6. First-party app clones

The system apps a Mac user touches daily are rebuilt in ShelfKit so they look and behave like Golden Gate's, not like KDE apps. Content apps (browser, mail) stay third-party; Music is the exception (6.8).

| App | Status (26 Dec) | Backend | Open items |
| --- | --- | --- | --- |
| Finder | Done | KIO, KIO thumbnailers, Baloo | Connect to Server untested against a real server; only the seven tag colours |
| System Settings | Partial | NetworkManagerQt, BluezQt, PulseAudioQt, PowerDevil, KScreen, AccountsService, CUPS | Add users and passwords need a polkit flow; Startup Disk display-only |
| Quick Look | Done | Poppler-Qt6, QtMultimedia, sandboxed Office reader | Office charts, pictures and legacy .doc/.xls/.ppt |
| Preview | Partial | Poppler-Qt6, qpdf, libheif | No real printer test; some PDF form widgets |
| Screenshot | Done | KWin screenshot D-Bus, PipeWire | Mic and system audio in recordings tested with made-up devices only |
| Terminal | Done | konsolepart | Cmd+D needs one shortcut change |
| Activity Monitor | Partial | KSystemStats, nouveau memory query | nouveau reports no GPU load or per-process GPU use; no energy source |
| App Store | Partial | libflatpak (works), PackageKit | PackageKit not installed |
| TextEdit | Done | QTextDocument, safe-save | Tables and spelling are there; a table inside a table is not. |
| Calculator | Done | Exact-fraction engine, Basic/Scientific/Programmer/Convert | Math Notes missing |
| Archive Utility | Done | libarchive | Encrypted 7z/rar need the 7zip package |
| Music | Done | YouTube Music in a dedicated Zen profile + Better Lyrics | Fidelity gaps in 6.8 |
| Disk Utility, Font Book, Console, System Information | Later | UDisks2, fontconfig, journald, Solid | — |

### 6.1 Finder

- Window: sidebar (Favorites: Recents, Applications, Desktop, Documents, Downloads, home; Locations: drives, network, Trash; Tags: 7 colours), unified toolbar (back/forward, view switcher, group, share, tags, actions, search), path bar and status bar toggles, tabs (Cmd+T).
- **Views:** Icons, List (sortable, disclosure triangles), Columns (Miller columns with preview column), Gallery. Per-folder view memory.
- Spring-loaded folders on drag hover, Get Info (Cmd+I) panel, Go to Folder (Cmd+Shift+G), hidden files (Cmd+Shift+.), Enter renames, Cmd+Delete to Trash, Cmd+Shift+Delete empties Trash with confirmation, Cmd+Down opens, Cmd+Up parent.
- Network: SMB, SFTP, WebDAV through KIO; Connect to Server (Cmd+K).
- Applications folder is a virtual view of installed `.desktop` apps with real icons.
- **Done when:** Column view browses a 10,000-file folder smoothly and thumbnails appear lazily.

### 6.2 System Settings

- Golden Gate layout: sidebar with Apple-account-position user card (avatar + name, no Apple ID), search field, grouped panes; right side uses inset grouped lists, toggles, pop-up buttons and info sheets exactly as Golden Gate.
- **Panes in 1.0:** Wi-Fi, Bluetooth, Network, Notifications, Sound, Focus, Screen Time-position (skip), General (About, Software Update via pacman/Flatpak, Storage, Login Items, Language & Region, Date & Time, Sharing, Startup Disk), Appearance (incl. Liquid Glass slider), Accessibility, Control Center, Siri-position (Agent settings, 7.5), Spotlight, Desktop & Dock, Displays (resolution, refresh rate, arrangement, Night Shift), Wallpaper, Screen Saver, Battery, Lock Screen, Users & Groups, Passwords-position (skip), Keyboard, Trackpad, Mouse, Printers & Scanners.
- Every pane is ours; no KCM is ever shown. Settings search indexes every label; `x-shelf-settings://<pane>` deep links work from Spotlight.
- Privileged changes use a macOS-style password sheet backed by polkit.
- Next: choosing the font and the icons in Appearance, and the music service (10.1).

### 6.3 Quick Look

- `shelf-quicklook` service: Space in Finder, Desktop and Open/Save dialogs; D-Bus API for other apps. Arrow keys move through the selection; Cmd+Enter / "Open with Preview".
- Handles images (incl. HEIC), PDF, video and audio, text and code with highlighting, Markdown, Office files via a LibreOffice headless thumbnail fallback.

### 6.4 Preview

- Images and PDFs: sidebar thumbnails, zoom, rotate, crop, adjust size, export as; Markup toolbar (shapes, text, arrows, highlight, signature), PDF page reorder/delete/insert, form fill.

### 6.5 Open and Save dialogs

- ShelfKit implements the Golden Gate sheet-style Open/Save panels and registers them through `xdg-desktop-portal` (a Shelf portal backend for FileChooser), so Flatpak, Firefox and GTK apps get our dialogs too.

### 6.6 Terminal

- Golden Gate Terminal look: profiles (Basic, Pro, Homebrew-style, Ocean…), tabs, split panes, SF Mono, Cmd shortcuts native. Engine: konsolepart (libvterm dropped). Cmd+D split needs KWin’s Peek at Desktop moved off Meta+D in the user’s kglobalshortcutsrc; shelf-firstrun prints the line.

### 6.7 Activity Monitor, App Store and the rest

- **Activity Monitor:** CPU, Memory, Energy, Disk, Network tabs; process table with inspect/quit/force quit; GPU history window. It should look like macOS 27's (owner, 31 Dec 2026): `27-Golden-Gate-Activity-Monitor.png` is the reference, columns and icons included.
- **App Store:** Golden Gate App Store layout (Discover, categories, Updates, search, product pages with screenshots); installs from Flathub via libflatpak and from Arch repos via PackageKit, behind one Get / Open / Update button. Arch packages and the AUR are sections of their own (owner, 30 Dec 2026; the AUR was left out before). An AUR package is code from a stranger: the store says so, shows its build files before the first build and what changed before an update, builds as the user and never as root.
- 1.1 and later apps follow the same rule: ShelfKit UI, existing Linux backends.

### 6.8 Music

Music is Golden Gate’s Music app rebuilt over YouTube Music: the YouTube Music web app runs in a dedicated Zen browser profile in app mode (`shelf-music`), with Shelf’s reskin and Better Lyrics injected. To the rest of Shelf it is a native app named Music. See `docs/music.md`.

**Built (26 Dec):** own menus (Music, Controls, Window) with “Lyrics and Themes…” opening `shelf-music --lyrics`; Dock menu with song, Play/Pause, Next, Previous; Now Playing in Control Center and on the lock screen with artwork, progress and seeking; media keys registered as the session’s media controller, working while locked; Music told apart from an ordinary Zen window by its profile.

**Must match Golden Gate Music:**

- **Window layout:** sidebar with Search at the top, then Home, New, Radio; Library (Recently Added, Artists, Albums, Songs, Made for You); Playlists. Edge-to-edge sidebar with coloured icons (2). No YouTube chrome, logos or ad slots visible anywhere.
- **Toolbar player:** shuffle, previous, play/pause, next, repeat on the left; the centre “now playing” panel with artwork, title, artist and a scrubber that shows elapsed/remaining time on hover; volume slider, Lyrics and Up Next buttons on the right.
- **Lyrics:** right-hand pane with time-synced lines, the current line bold and large, past lines dimmed, click a line to seek. Full Screen Player with artwork-derived animated gradient background.
- **MiniPlayer:** Window > Switch to MiniPlayer (Opt+Cmd+M), a small always-on-top glass window with artwork and controls.
- **Menus:** the full Golden Gate set (Music, File, Edit, Song, View, Controls, Account, Window, Help); items without a YouTube Music equivalent are disabled, never faked.
- **Shortcuts:** Space play/pause, Cmd+Right / Cmd+Left next/previous, Cmd+Up / Cmd+Down volume, Cmd+L go to current song, Cmd+F search, Cmd+U Up Next. Map each to YouTube Music’s own keys.
- **Closing:** Cmd+W or the red button closes the window while playback continues; Music stays running with its Dock dot and no minimized tile (the current tile is a fidelity bug). Clicking the Dock icon reopens the window. Cmd+Q stops playback and quits.
- **Notifications:** optional song-change banner with artwork, as in Music’s settings.
- **Never shown:** Apple-only badges (Lossless, Dolby Atmos) or Apple Music Sing; the catalogue is YouTube Music’s and the UI must not claim otherwise.
- **Done when:** a Golden Gate Music screenshot and a Shelf Music screenshot with the same album playing pass the section 12 still test, light and dark.

### 6.9 Mac apps (spike done, the rest after 1.0)

Owner request, 29 Dec 2026, after [Reef](https://cutefish.org/reef/), the part of the Cutefish desktop that runs unmodified Mac apps on Linux: the app's own machine code runs directly on the processor, against rewritten versions of AppKit, Foundation, SwiftUI, Metal and the rest.

**What it should be like on Shelf:**

- **Install:** open a `.dmg` or `.zip` in Finder and drag the app into Applications, as on a Mac. The first Mac app offers to install the runtime, with one click and its size shown. Dragging the app to the Trash removes it.
- **At home:** ordinary windows with Shelf's traffic lights, corners and shadow; the app's menus in the menu bar, its icon and badge in the Dock, menu bar extras beside the clock, notifications in Notification Center, and entries in Spotlight and the Apps view.
- **Files:** a Mac app is offered under Open With for the documents it says it can open.
- **Honest:** an app that can't run says why in a dialog, never nothing. A list shows which apps were tried and how well they run.

**Spike, 30 Dec 2026: Reef runs on Arch, inside Shelf, without Cutefish.** Tried in a virtual machine only (Arch, KWin 6.8.4-3, Shelf r836, drawing with the processor).

*Where it comes from* (read at the source):

- A public, signed package archive of its own, `https://download.cutefish.org/reef`, suite `trixie-nightly`, for Debian 13 on amd64 and arm64. The address and the key are in Cutefish's [packaging repository](https://github.com/cutefishos/packaging) (`cutefish-reef.sources`). It isn't in the archive under `/debian`, which is why it wasn't found on 29 Dec. No account, payment or terms to accept.
- Tried: `cutefish-reef 0.1~git20261229181143.9d1fc06`, 20 MB, with `cutefish-toolkit` (4 MB) and `cutefish-webkit` (36 MB). Signature (key `2C11 30F7 0FA5 5D93 13D5 B1FC 2079 923F 227A D01E`) and checksums are right. Nightly builds only, no release yet.
- Licence: the package puts Reef's own files under BSD-3-Clause, which allows passing the binaries on. The [site](https://cutefish.org/reef/) calls it "free to use", with the source closed for now and to be opened later. Ask the author before Shelf hands it to anybody.
- The [first post](https://cutefish.org/blog/running-mac-apps/) (23 Oct) says "only on Cutefish". That is what it is made for, not a lock.
- By its site: Intel or Universal builds only on this PC; no Mac App Store, in-app purchases, iCloud, Sign in with Apple or AppleScript.

*What it needs:* no root rights to run, no service, no setuid file, no kernel module. Arch lacks 12 of its Debian libraries (45 MB, among them ICU 76 and a libcurl for OpenSSL 3); they went into a folder of their own. The unchanged Debian packages in a sandboxed Debian folder run too, but without sound so far. CotEditor had no network connection open; Itsycal looked for its own update by itself.

| Tried in the Shelf session | Result |
|---|---|
| CotEditor 7.2.1, Hex Fiend 2.18.1 (not on Reef's list), IINA 1.5.2, Itsycal 0.15.15 | all four start and do their job |
| Typing, copy and paste with TextEdit both ways | works; Reef takes Ctrl as Cmd, so Shelf's Cmd keys fit (A, C, V, S tried) |
| Files | opens and saves real files; Cmd+O brings Shelf's own Open panel |
| Sound and video | IINA plays both; the test tone was measured at the machine's sound output |
| Title bar | the app draws its own, with Cutefish's grey round buttons; moving, minimizing into the Dock and full screen work |
| **Resizing by the edges** | **doesn't work**: Cutefish's toolkit leaves it to Cutefish's compositor |
| Shadows | none, on windows and menus |
| **Menu bar** | **only Shelf's stand-in menus**; the app's own menus go over a private Cutefish protocol |
| Dock | a letter tile and the raw id; with a desktop entry made by hand the real icon |
| Menu bar extras | Itsycal's date appears beside the clock; its calendar opens in the middle of the screen, not under it |
| **Quitting** | Ctrl+Q ends the app. **Shelf's Cmd+Q, menu and Dock only close the windows**: the app runs on without a Dock icon |

*Not tried:* a real graphics card (this PC's driver above all), dragging files, notifications, printing, installing from Finder, hours of use. Darling wasn't looked at, as Reef runs.

**Recommendation:** go on after 1.0, as an optional extra. It isn't ready for daily use on Shelf: without menus, resizing and a proper Quit, apps feel broken. Cutefish's protocols for menus, resizing, shadows, placement and status items are public (BSD), so Shelf can answer them in KWin without Reef's source; that is the bulk of the work, and whether a KWin plugin can do it is the next thing to find out.

**Order of work:**

1. Done: the spike above.
2. **Ask Reef's author** whether other desktops are welcome, whether the BSD licence on the binaries is meant, and whether releases are planned.
3. **Try it on the owner's graphics card,** in a throwaway account, before any code is written.
4. **Bridge, in this order:** quitting, resizing and shadows, menus, Dock name and icon, status item position, Open With, notifications.
5. **Package** for Arch with its Debian libraries in a folder of their own, pinned to a tried version, never a dependency of Shelf. ICU, OpenSSL and the like change on Arch all the time; the pinned copies keep Reef from breaking with them, and need updating for security.
6. **Not planned:** writing such a runtime for Shelf. Reef's author counted about 460,000 lines in November.

**Rules:** nothing taken from macOS goes into it. A closed-source runtime and downloaded apps run with the user's full rights, so the first-run dialog says so, and nothing is installed without the owner's yes.

**Done when:** three Mac apps the owner chose install from their developers' downloads and pass the third-party comparison in 12.5.

## 7. Siri replacement: Jarvis on Claude Opus 5.5

Shelf's assistant is a voice-and-text agent named Jarvis, running Claude Opus 5.5 (`claude-opus-5-5`) through the Anthropic Messages API with streaming and tool use. It sits where Siri sits: the menu bar button, the Ask half of Spotlight, and its own app.

### 7.1 Process

- `shelf-agent`: Python 3 daemon using the standard-library HTTPS client (no SDK), a systemd user service on D-Bus `org.shelf.Agent1`, about 24 MB PSS. UI lives in `shelf-shell` and the Jarvis app.
- **Sign-in:** default is the owner’s Claude plan through the official Claude CLI (Settings > Jarvis > Install…, Sign In…). An Anthropic API key in the Secret Service is the alternative. Model: Claude Opus 5.5 either way.
- Spend cap and local token accounting apply in API-key mode; plan mode is bounded by the plan’s own usage limits.
- Prompt caching on the system prompt and tool definitions (API-key mode).
- **Local fast path:** timers, volume, brightness, Dark Mode, Wi-Fi/Bluetooth and "open \<app>" never leave the machine (2.7 ms measured).

### 7.2 Voice

- **Speech-to-text:** whisper.cpp, local, Vulkan backend (works on NVK) or CPU.
- **Text-to-speech:** Piper, local, a British male voice by default; speaks sentence by sentence as tokens stream.
- **Triggers:** menu bar button; Opt+Space (push-to-talk while held, toggle on tap); Spotlight mic; optional wake word "Jarvis" via openWakeWord, off by default, mic indicator in the menu bar whenever listening.
- **Latency targets:** first spoken word ≤ 1.5 s after the user stops talking for API requests, ≤ 300 ms for fast-path commands.

### 7.3 UI

- Golden Gate Siri visuals: glowing animated edge around the screen while listening; a small pill that expands into the answer card; rich cards (weather, calendar, files, settings toggles); "+" to attach files or a screenshot; follow-ups in place.
- Jarvis app (Siri app position): full chat history, search, pinned conversations.
- Systemwide **Ask Jarvis** in context menus for selected text and images, and **Write with Jarvis** in any ShelfKit text field (rewrite, proofread, summarize).

### 7.4 Tools and permissions

| Tier | Tools | Rule |
| --- | --- | --- |
| Read | Spotlight/Baloo file search, read file, list apps and windows, system status, calendar, weather, clipboard (on request), web search (Anthropic server-side tool) | Runs without asking |
| Reversible actions | Open apps/files/URLs, settings toggles, window arrange, screenshots, notes, reminders, timers | Runs, shows an Undo chip |
| Consequential | Shell commands, writing/moving/deleting files, installing packages, sending email or messages, anything needing root | Always a confirmation sheet showing exactly what will run; root goes through the polkit password sheet, Jarvis never sees the password |

- **Screen awareness:** on invocation only, and only if enabled: the focused window's screenshot (KWin screenshot API) plus its accessibility text (AT-SPI).
- **MCP client:** Jarvis can load MCP servers (GitHub, Strava, Slack, etc.) configured in Settings; MCP tools inherit the tier rules above.
- **Prompt-injection rule:** text from files, web pages, emails or MCP results is data. Any consequential action proposed because of such content always needs confirmation, even if a rule would otherwise allow it.
- **Computer use** (driving mouse/keyboard on arbitrary apps via KWin fake input): 1.1, behind its own toggle.

### 7.5 Settings pane and memory

- Siri-position pane: Jarvis on/off, voice, wake word, hotkey, screen awareness, MCP servers, spend cap and usage chart, personality (editable system prompt).
- Memory: local SQLite of facts the user asked Jarvis to remember, viewable and deletable in Settings; conversation history kept locally, retention configurable.
- **Account:** In plan mode Jarvis draws on the owner’s Claude plan limits. In API-key mode usage is billed per token, and Anthropic's API terms require an adult account holder.

## 8. GPU: open-source NVIDIA stack

This section is about the owner's PC. Other hardware and drivers: 10.1.

Shelf targets nouveau (kernel) + NVK (Mesa Vulkan) on the owner's RTX 3060, because the proprietary driver fails to read the Gawfolk GF240A's 200 Hz mode over DisplayPort while nouveau exposes it. This is a whole-machine change: the Hyprland session moves to nouveau too.

### 8.1 What to expect

- Reclocking and power management on RTX 20/30/40 depend on nouveau's GSP firmware support, merged in Linux 6.7 ([Phoronix](https://phoronix.com/news/Nouveau-NVK-One-Win)). Without GSP active, performance is unusable.
- NVK has been closing the gap through 2026 ([Phoronix, Mesa 26.2](https://phoronix.com/news/NVK-Mesa-26.2-Performance)), but games still run at around half the proprietary driver's speed in recent testing ([Phoronix, July 2026](https://www.phoronix.com/review/nvidia-rtx-5090-laptop-linux/3)). The desktop is far lighter than games and should be fine; heavy gaming will suffer.
- **CUDA is gone.** The owner's llama.cpp CUDA build and Ollama's CUDA path stop working; rebuild llama.cpp with the Vulkan backend. whisper.cpp for Jarvis uses Vulkan or CPU.

### 8.2 Setup (developer does this first, on the owner's machine)

1. Move the old EDID override out of the way, not delete it: `/lib/firmware/edid/gf240a.bin`, the mkinitcpio drop-in and the Limine kernel-parameter entry go to `/root/shelf-backup/nvidia/` with a README. The override was a proprietary-driver workaround and can pin the wrong mode on nouveau.
2. Remove `nvidia-open-dkms` and `nvidia-utils` (leave them in the pacman cache for rollback); install `mesa`, `vulkan-nouveau`, `linux-firmware-nvidia` (or whichever package currently ships the GSP blobs in Arch).
3. Remove any `nvidia-drm.modeset`/blacklist-nouveau parameters from Limine and mkinitcpio; rebuild the initramfs.
4. Reboot and verify: `dmesg | grep -i gsp` shows GSP loaded; `vulkaninfo --summary` lists NVK; `glxinfo -B` shows a Mesa renderer (note whether it is nouveau GL or Zink on NVK); KWin's Displays page offers 200 Hz on DP-1.
5. Document the rollback (reinstall from cache, restore the backup, rebuild initramfs) in the repo README.

### 8.3 Rendering budget on NVK

- `shelf-glass` must ship three quality levels (Full, Reduced: lower blur passes and no edge lens, Off) and pick automatically if frame time exceeds budget.
- **Budget at 1440p 200 Hz:** 5 ms per frame total. Glass ≤ 1.5 ms with 10 glass surfaces visible; Dock magnification and Mission Control must hold 200 fps.
- CI can't test NVK hardware; the owner's machine is the reference box, with AMD and Intel as secondary checks. As built, KWin uses legacy modesetting on nouveau because the atomic ioctl stays hidden unless booted with nouveau.atomic=1; test that as a second Limine entry, since atomic is needed for VRR, HDR and overlay planes. Mesa 26.3.1’s zink-on-NVK leaks 0.15–0.2 MB per destroyed GL context; the shell caps the damage by keeping a window kind after its third reopening, and mesa-context-leak.md should be filed upstream.

## 9. Repo, packaging and install

One private monorepo, built into local Arch packages with `makepkg`; installed on the owner's existing Arch install beside Hyprland.

### 9.1 Repo layout

```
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
```

`design/reference-pack/` and anything under the Apple asset pack are gitignored and never committed.

### 9.2 Packages

- Split PKGBUILDs: `shelfkit`, `shelf-shell`, `shelf-kwin`, `shelf-decoration`, `shelf-apps`, `shelf-portal`, `shelf-agent`, `shelf-themes`, `shelf-session`, `shelf-keyd`.
- Meta-package `shelf-desktop` depends on: `kwin`, `plasma-workspace` (for its libraries and session, not its UI), `kscreenlocker`, `sddm`, `plymouth`, `xdg-desktop-portal-kde`, `polkit-kde-agent`, `networkmanager-qt`, `bluez-qt`, `pulseaudio-qt`, `powerdevil`, `kscreen`, `baloo`, `kio-extras`, `packagekit-qt6`, `flatpak`, `poppler-qt6`, `libheif`, `libvterm`, `keyd`, `ddcutil`, `kvantum`, `mesa`, `vulkan-nouveau`, `python-anthropic` (or a venv), `whisper.cpp-vulkan`, `piper-tts` (AUR names to be confirmed).
- A pacman hook rebuilds/warns when `kwin` updates, since KWin plugins break across Plasma releases.

### 9.3 First run

- `shelf-firstrun` runs once per user in the first Shelf session: imports the asset pack (or tells the owner it's missing), writes Shelf-owned keys in `kdeglobals`, `kwinrc`, GTK settings, Flatpak overrides and fontconfig.
- Before touching any existing config file it copies it to `~/.local/share/shelf/backup/<timestamp>/`, and it never overwrites a file Shelf didn't create without asking.

### 9.4 Install, for the owner

1. Do the GPU switch in 8.2 and confirm 200 Hz in the Hyprland session first.
2. Build and install: `cd shelf/packaging/arch && ./build-all.sh` (runs `makepkg -si` per package in dependency order).
3. `sudo systemctl enable keyd sddm` (switching display manager only if the owner isn't already on SDDM).
4. Import the asset pack: `shelf-assets import ~/apple-assets && shelf-assets check`.
5. Log out, pick **Shelf** at the login screen.

## 10. Milestones

Seven milestones, planned at about 36 weeks for one full-time developer; each ends at a gate the owner checks before the next starts. Actual: code for all seven landed in about four weeks; gate status is in section 0. Nothing visible ships as a restyled KDE app at any gate after M1.

![Chart: Shelf reaches 1.0 in about 36 weeks (Shelf roadmap · 7 milestones, 36 weeks)](images/chart-85bcdcb29783006a.png)

*The text below describes the image above and may be incomplete or inexact.*

+ One developer, weeks from kickoff; each diamond is a milestone gate
+ wk 0 · wk 6 · wk 12 · wk 18 · wk 24 · wk 30 · wk 36
+ M0 Foundation and GPU
+ M1 Core shell
+ M2 Polish and system UI
+ M3 Spaces and motion
+ M4 Finder and Settings
+ M5 Jarvis and apps
+ M6 Dogfood to 1.0

1. **M0 Foundation and GPU (wk 1–2).** Gate: nouveau+NVK at 200 Hz with GSP active; repo, CI and token generator in place; asset importer imports SF fonts and cursors; an empty Shelf session starts and the Hyprland session still works.
2. **M1 Core shell (wk 3–8).** ShelfKit core, `shelf-glass`, `shelf-decoration`, menu bar with global menu and fallback, Dock, notification banners, keyd Cmd layer. Gate: owner can work a full day in Shelf with third-party apps.
3. **M2 Polish and system UI (wk 9–14).** Calibrate every token against the reference pack; Spotlight (search half), Control Center, Notification Center panel and widgets, HUDs, screenshots, login, lock, Plymouth. Gate: side-by-side screenshot test of menu bar, Dock, Control Center and Spotlight passes the owner's eye test.
4. **M3 Spaces and motion (wk 15–20).** Mission Control, App Exposé, Spaces, fullscreen Spaces, Cmd+Tab, Apps view, gestures, Genie, Hide. Gate: all gestures track 1:1 at 200 Hz.
5. **M4 Finder and Settings (wk 21–28).** Finder (all four views), Quick Look, Open/Save portal, System Settings (all 1.0 panes), Terminal. Gate: no KDE UI is reachable from any Shelf surface.
6. **M5 Jarvis and apps (wk 29–33).** `shelf-agent` with voice, tools, permission tiers and MCP; Ask in Spotlight; Preview, Activity Monitor, App Store. Gate: Jarvis completes 20 scripted tasks with correct confirmations and no unconfirmed consequential action.
7. **M6 Dogfood to 1.0 (wk 34–36).** First-run, packaging, rollback docs, performance pass, 14-day dogfood. Gate: the daily-use bar in section 1.

After 1.0: Mac apps (6.9, once the spike in 10.1 says they can work), TextEdit, Calculator, Archive Utility, Jarvis computer use, per-display Spaces investigation, Disk Utility.

### 10.1 Next up (owner, 29 Dec 2026)

**Phone: now (owner, 31 Dec 2026; before that "much later").** It should do for an Android phone what Apple's devices do together, as far as Android allows, and the app wears Liquid Glass too. An iPhone app comes later, so the protocol names nothing that only Android has without saying so. He has agreed to Google's Android SDK licence. Branches: `gg-phone` (app and protocol), `gg-link` (the PC's side). A connection to an Android phone as Apple's Continuity does it: texts, notifications, the phone's screen on the desktop. First an Android app of Shelf's own (`android/`) that pairs with the PC, and Shelf's side of it. Continuity is no longer a non-goal for Android. Everything stays on the local network, encrypted between two paired devices; no account and no server.

**App Store: Arch packages and AUR (owner, 30 Dec 2026).** See 6.7.

**Version numbers (owner, 30 Dec 2026).** The build number is the version: r839 is v0.8.39, r1000 is v1.0.0. `tools/version.sh` makes it for packages, programs and releases; packages carry the commit behind it (`0.8.39.5d8e7a4`).

**Jarvis belongs to a contributor (owner, 30 Dec 2026).** `agent/`, `apps/jarvis/`, Settings > Jarvis, the voice pill, Write with Jarvis and the Jarvis cards in Spotlight are theirs: no changes there from anybody else, not even drive-by fixes. Report what you find instead.

The next things to build, in this order unless the owner changes it. **1 has high priority**; the free release (6) matters as much as Ollama (5), and the font and the icons (2, 3) already prepare it. On the owner's PC Shelf's look stays Golden Gate: every choice here has a way back to it, and the checks of section 12 run with it.

**1. Any PC, any graphics driver (high priority).** So far Shelf has run on one computer: Ryzen 5 4500, RTX 3060 on nouveau and NVK, two 1080p monitors, no battery.

- **Goal:** the same packages start and work on AMD, Intel and NVIDIA graphics, the last with nouveau or with NVIDIA's own driver, on desktops and laptops, in a virtual machine, and without a usable graphics card.
- **Nothing assumed:** find what depends on this PC (memory saving in `shell/backend/surfacememory`, the glass effect, `install.sh`, GPU numbers in Activity Monitor and About, sizes and rates taken from the two monitors) and decide it by what the machine can do. The switch to nouveau (8) becomes a choice, never part of the install.
- **Glass by strength:** measured at the first login, with the simpler levels for weak graphics and a flat look when only the processor draws. The owner can choose another level.
- **Only what is there:** battery, lid, brightness, touchpad, touch screen, Wi-Fi, Bluetooth, fingerprint reader and several graphics cards each work or their controls are absent. A mix of scales, from 1x to 3x.
- **Never a black screen:** when Shelf's session can't start, the login screen says so and offers the fallback session.
- **Start from a USB stick:** an image to try Shelf without installing it, then an installer. Arch on x86-64 first; CachyOS counts as Arch, with its own kernel and repositories; other distributions and ARM are not planned yet.
- **Tests:** virtual machines (virtio and software drawing) on every round; a list of real machines with what was tried on each. Drivers nobody has tried are called untested, not supported. There is one tester, with a CachyOS PC on NVIDIA's driver. AMD, Intel and laptops can only be covered by virtual machines for now, which don't show driver faults, so they stay "untested" in the list.
- **Done when:** the daily-use bar of section 1 passes on the tester's PC and in the virtual machines, each from a fresh install.

**2. Font (Settings > Appearance).**

- A "Font" row: a pop-up of the installed fonts, each name drawn in its own font, "SF Pro (Default)" at the top. A second row for the fixed-width font (Terminal, code), default SF Mono.
- Counts at once and everywhere without logging out: menu bar, Dock, panels, window titles, all Shelf apps, and other apps through fontconfig and the GTK and Qt settings. The lock and login screens follow.
- Symbols stay Apple's whatever the font. Letters a font lacks come from SF Pro.
- To do in the code: `tools/gen-tokens.py` fixes the families when Shelf is built, and `decoration/` and `shelfkit/src/icons.cpp` name SF Pro directly; all of them have to read the setting.
- Done when: a wide, a narrow and a Hebrew or Arabic font leave no text cut off without an ellipsis (`long-names.py`), and going back to SF Pro gives the same pictures as before.

**3. Icons (Settings > Appearance).**

- "Customize Icons…" opens a sheet with all apps, a search field and a preview. Choosing an app offers a picture (PNG or SVG, also by dropping it), an icon from an installed icon theme, or the original.
- An "Icon set" row: Shelf's own (default) or an installed icon theme for everything it covers. A single icon the owner chose always wins.
- Pictures are fitted to the macOS shape like any app's own icon, with "Use as is" for art that has its shape already. The same icon shows in the Dock, Spotlight, Apps, Finder, Cmd+Tab, Notification Center and Settings, at once.
- Lives in `~/.local/share/shelf/icons`, so an update never overwrites it. In the code it is a new first step of the resolver (`docs/icons.md`).
- The Clear and Tinted icon styles, greyed out today, belong to the same work.

**4. Music: choose your service.**

- **The Setup Assistant asks "Which music service do you use?"**: YouTube Music, Spotify, Apple Music, others later, or none. Settings can change it any time. Only what the chosen one needs is installed, after showing what that is.
- **One Music in the Dock:** the chosen service *is* Shelf's Music app: its icon and name in the Dock, Spotlight and the Apps view, the media keys, Now Playing in Control Center and on the lock screen, song banners. No second icon for the same thing.
- **A family look:** each service keeps its own style, with the same window, sidebar, player and lyrics places as far as the service allows.

| Service | What there is on Linux | How |
| --- | --- | --- |
| YouTube Music | its web app | built: `shelf-music` with Shelf's reskin and Better Lyrics (6.8) |
| Spotify | its own app (`spotify-launcher` in Arch's repos, or Flathub) | download it and make it Music |
| Apple Music | no app by Apple; its web player | the web player in a window of its own, as for YouTube Music |
| Others | mostly web players | later, the same way |

- **Spotify's own app brings its own lyrics**, so the question of fetching them is gone: no cookies, no undocumented addresses.
- **Open: how far Spotify can be restyled.** Its app unchanged gets Shelf's window, menus and Music icon, but its inside stays Spotify's. More takes changing the app (as Spicetify does; an update can break it, and Spotify's terms have to be read first) or its web player with a reskin like YouTube Music's. Start with the unchanged app.
- **Web players need Widevine** to play protected music; Zen has to have it, and a free Shelf can't include it. Check this first for Apple Music.
- **Apple Music is built but hidden** (owner, 29 Dec) until somebody with a subscription has heard full songs on Linux. Flathub's Spotify stays the way to Spotify unless the owner objects.
- Done when: each of the three is chosen in the Setup Assistant on a fresh account, plays, answers the media keys and shows in Now Playing.

**5. Jarvis on local AI through Ollama (Settings > Jarvis).**

- A third way to run Jarvis beside the Claude plan and the API key: "On this computer (Ollama)", with a list of the models Ollama has, and plain words when Ollama isn't installed, isn't running or has no model.
- Ollama answers the same Messages API that `agent/shelf_agent/api.py` speaks, with streaming, tools and pictures (tool_choice is missing), so the engine, the tools and the cards stay as they are.
- **Private means private:** with a local model chosen nothing goes to Anthropic. When it fails Jarvis says so and never switches to Claude by itself. Only this computer's address is accepted.
- The permission sheets of 7.4 stay exactly as strict: small models follow injected instructions more easily and call tools wrongly more often. Tools a model can't handle are left out, and Settings says so.
- **Unknown until tried:** speed. Ollama uses NVIDIA cards through NVIDIA's own driver, which this PC doesn't use (8). The way left is Vulkan (`ollama-vulkan` in Arch's repos) on NVK, which Ollama's documentation doesn't mention. The card's 12 GB are shared with the desktop, and this driver has crashed under load before, so the first test runs in a session that may die. If it isn't stable, the processor does the work, slower.
- Done when: the 20 scripted tasks of M5 run with one local model, with a list of what it managed, and no unconfirmed consequential action.

**6. Ready to be free software.** Nothing is published before the owner says so.

- **A free Shelf has nothing of Apple's in it:** no SF fonts, SF Symbols, icons, cursors, wallpapers, sounds, pictures or stills, and no logo. Apple's licences don't allow handing them out. This is why fonts and icons become a choice (2, 3).
- **Its own default look:** free fonts (Inter is the fallback already), and an icon, symbol, cursor, wallpaper and sound set of its own or under a free licence. These have to be complete: a free Shelf must not look like one with holes.
- **The owner's pack stays possible:** files from `~/.local/share/shelf/apple-assets` replace the defaults on his PC, outside the repository. Shelf never downloads them and doesn't tell people where to get them.
- **A new repository:** Apple's files are in this one's history (about 1,900 files today), so it can never be made public. The free one starts from a clean export; a check in CI fails on any Apple file. Secrets, names, paths and pictures of the owner are looked for as well.
- **Names and likeness:** Finder, Spotlight, Mission Control, Liquid Glass and others are Apple's names, and a desktop that copies Apple's look can draw a complaint even without Apple's files. The free one needs its own names, and advice from somebody who knows this law before it goes out. **Not settled.**
- **Licence (chosen 29 Dec):** GPL version 3 for Shelf's own code; the KWin effects stay GPL-2.0-or-later, like KWin's blur, of which the glass is a fork. What was taken in keeps its own licence: `LICENSING.md`.
- **For others to use:** no step that needs the owner's accounts or PC, a README, how to build and to report a bug, and a word on which services Shelf talks to.
- **Done when:** a stranger can build the clean export on a fresh Arch, the asset check passes, and it looks finished without a single file of Apple's.

**7. Mac apps: the spike of 6.9.** Done on 30 Dec in a virtual machine: Reef runs on Arch inside Shelf, with gaps in menus, resizing and quitting (6.9). The next step waits for the owner. Reef is closed source, so it can be an extra for a free Shelf but never a part of it.

## 11. Budgets, testing, risks and handoff

### 11.1 Performance budgets

| Measure | Budget |
| --- | --- |
| Frame time at 1440p 200 Hz, desktop with 10 windows | ≤ 5 ms, no dropped frames during Dock, Mission Control, Spaces |
| `shelf-glass` GPU cost | ≤ 1.5 ms per frame |
| `shelf-shell` idle RAM / CPU | ≤ 250 MB PSS after normal use / < 1% |
| Whole Shelf session idle RAM | ≤ 1.4 GB PSS |
| Spotlight visible after Cmd+Space | ≤ 80 ms |
| Login to usable desktop (NVMe) | ≤ 3 s |
| Jarvis first spoken word | ≤ 1.5 s (API), ≤ 300 ms (fast path) |

### 11.2 Testing

- Develop inside nested KWin (`kwin_wayland --windowed`) so a crash never kills the session.
- Qt Quick Test for ShelfKit components; visual regression via KWin's screenshot API in a headless virtual KWin in CI, diffed against approved images.
- Reference-pack comparisons: an overlay tool that puts a Golden Gate screenshot at 50% opacity over the live Shelf surface for pixel alignment.
- Jarvis: a scripted task suite (20+ tasks) run against a mock API and once per milestone against the real API, checking that every consequential tool call was confirmed.
- Hardware: the owner's RTX 3060 on NVK is primary; also a laptop with a touchpad (gestures, battery, backlight) and a mixed-scale two-monitor setup.

### 11.3 Risks

| Risk | Effect | Mitigation |
| --- | --- | --- |
| KWin and Plasma library API/ABI changes every release | Plugins or shell break after `pacman -Syu` | Pin in CI, rebuild hook, owner holds `kwin` updates until CI is green |
| NVK performance or bugs | Glass stutters, 200 Hz unstable | Glass quality levels, rollback path to the proprietary driver (8.2) |
| Global menu gaps (GTK4, Electron) | Some apps only get fallback menus | Fallback menus; accept as known limit |
| Scope: cloning Finder and Settings | Schedule slips past 36 weeks | Milestone gates; 1.1 list absorbs overflow |
| Opus API cost | Surprise bills | Local fast path, prompt caching, hard monthly cap |
| Jarvis acting on injected instructions | Unwanted file or shell actions | Permission tiers, confirmation sheets, content-is-data rule (7.4) |
| Nouveau runs KWin in legacy (non-atomic) modesetting | No VRR or HDR, fewer overlay planes | Try nouveau.atomic=1 as a second Limine entry |
| Alt-as-Cmd remap | Breaks Alt shortcuts in games/tools | Per-app exception list |
| Mac apps depend on Reef: closed source, one author, made for another desktop | It runs on Shelf (spike, 30 Dec), but a nightly build can break it or change its private protocols | Optional package pinned to a tried version; nothing else in Shelf relies on it |

### 11.4 Handoff checklist

- [ ] Owner captures the Golden Gate reference pack (section 2) and shares it privately with the developer
- [ ] Owner assembles the Apple asset pack (4.1)
- [ ] Owner signs Jarvis in with his Claude plan and asks one real question, then one with Screen on
- [ ] Developer gets SSH access to the owner's machine or a matching NVIDIA test box
- [ ] Private Git repo created; developer added
- [ ] Owner approves the GPU switch (8.2) before M0 starts
- [ ] Agree on weekly demo day and the gate review for each milestone

## 12. Fidelity: what “indistinguishable” means

Shelf is indistinguishable when a daily Mac user, shown matched Shelf and Golden Gate material, can’t tell which is which better than chance, and every surface passes the measured thresholds below. Looking close is not the bar; passing these tests is.

### 12.1 The blind test (final gate, after M6)

- **Material:** 20 matched still pairs and 10 matched clips (5–10 s each), same wallpaper, same content, same window positions, light and dark, captured at the same scale. Clips cover menus, Dock, Spotlight, Control Center, Notification Center, Mission Control, Finder, Settings, Music, an alert and a full-screen transition.
- **Viewer:** someone who uses a Mac daily and hasn’t seen Shelf’s development.
- **Method:** shown one item at a time in random order and asked “Mac or not?”; the owner runs it, so the viewer never sees file names.
- **Pass:** 18 or fewer correct out of 30 (60%, near chance). Any item the viewer calls out with a reason (“the shadow’s wrong”) goes on the fidelity backlog (12.6) whatever the score.

### 12.2 Measured thresholds per surface

Each surface is compared against its reference still or recording with `shelf-overlay` and the existing measurement tools (`desktop-shading.py`, `center-shading.py`, `motion-check.py`, `center-motion.py`).

| Property | Threshold | Tool |
| --- | --- | --- |
| Geometry (edges, padding, radii, icon positions) | Within 1 device pixel at 2x after alignment | `shelf-overlay` difference mode |
| Text layout (same string, same font) | Glyph positions within 0.5 px; same line breaks | overlay at 4x zoom |
| Solid fills and labels | ΔE2000 ≤ 1.5 | colour sampler |
| Glass and shading over the same wallpaper | Mean difference ≤ 4 of 255 levels; 99th percentile ≤ 16 | `desktop-shading.py`, `center-shading.py` |
| Shadows | Profile within 1% along a cut below the window | `desktop-shading.py` |
| Motion curves (scale, opacity, position) | RMS error ≤ 2% of the range over the whole move | `motion-check.py`, `center-motion.py` |
| Motion duration | Within ±8 ms | same |
| Interrupted motion (reversed halfway) | Same retarget behaviour as the recording | `motion-check.py` |
| UI sounds | Same file, same trigger moment within 1 frame | journal timestamps vs recording |

Current results already meet most of these in light mode (shading 1–4 of 255, shadows within 0.4–1%, centre-panel scale RMS 0.2–1.8%). Dark mode and several animations lack reference material (12.6).

### 12.3 Behaviours that give a clone away

These are the details a Mac user’s hands notice before their eyes do. Each must behave as in Golden Gate in every ShelfKit app and panel; where a third-party app can’t be reached, note it in 12.5.

**Text and typing**

- SF Pro’s size-specific tracking from Apple’s typography guidelines, applied automatically by point size; optical sizes switch as Apple’s do.
- Emacs-style keys in every text field: Ctrl+A/E (line start/end), Ctrl+K (kill to end), Ctrl+Y (yank), Ctrl+F/B/N/P, Ctrl+D/H, Ctrl+T (transpose). Physical Ctrl stays Ctrl, so these don’t clash with the Cmd layer.
- Double-click selects a word, triple-click a paragraph; Opt+drag-select in Terminal is rectangular.
- Press-and-hold a letter shows the accent popover (è é ê ë…) with number keys to pick; Ctrl+Cmd+Space opens the Emoji & Symbols viewer. Implemented in ShelfKit fields first, then as a Wayland input-method engine so third-party apps get it.
- Smart quotes, smart dashes, auto-capitalisation and the red dotted spelling underline, each following Settings > Keyboard > Text Input.

**Controls**

- Push buttons don’t highlight on hover; pressed state darkens; the default button is accent-filled, Return triggers it and Esc cancels.
- Pop-up buttons open their menu with the current item placed over the button, not below it.
- Switches, checkboxes and segmented controls animate their thumb or selection.
- Focus ring is an accent halo that animates inward; text fields always show it, other controls only when Keyboard Navigation is on.
- **Inactive windows desaturate:** selections turn grey, the default button loses its accent fill, traffic lights go grey.
- Tooltips appear after a hover delay, then instantly as the pointer moves between neighbouring items.

**Lists, tables and sidebars**

- Inset rounded selection rows; accent when the list has focus, grey when it doesn’t. Type-to-select by name. Sidebar sections collapse on hover-chevron.

**Scrolling**

- Overlay scroll bars that appear on scroll, fade when idle, widen on hover; Settings > Appearance offers Automatically / When scrolling / Always.
- Trackpad momentum and rubber-band elasticity at the ends; “Click in the scroll bar to: jump to the next page / jump to the spot” setting, with Opt-click inverting it.

**Menus**

- Open on mouse-down; drag-through and release selects. Once a menu bar menu is open, hovering moves between menus.
- Submenus use a safe triangle so diagonal moves don’t close them.
- A chosen item blinks once before the menu closes.
- Holding Option swaps alternate items in place (Close → Close All, Minimize → Minimize All, About → System Information).
- Typing selects items by name; long menus get scroll arrows; shortcut glyphs (⌘ ⌥ ⇧ ⌃) sit in a right-aligned column.
- Context menus open at the pointer and shift at screen edges.

**Windows**

- Resize from an invisible band just outside the visible edge, with resize cursors; Opt-resize from the centre; Shift-resize keeps the aspect ratio; double-click an edge to extend it to the screen edge.
- Document windows show a proxy icon in the title; Cmd-click the title for the folder path menu; clicking the title opens the rename/move popover; an unsaved document shows a dot in the close button.
- New windows cascade from the last one; dragged windows snap to screen edges and other windows.
- Sheets and alerts use Golden Gate’s layout: app icon above a bold title and informative text, all left-aligned, two buttons side by side and more of them stacked full width (corrected after Apple’s picture 27-Golden-Gate-Finder-Accessory-Permission.png); Cmd+D chooses “Don’t Save”.
- Opt+Cmd+W closes all of an app’s windows; Opt+Cmd+M minimizes all; Shift+click minimize plays Genie in slow motion.

**Hangs, errors and system prompts**

- An app that stops answering shows the spinning wait cursor over its windows, never KWin’s “not responding” dialog. Force Quit (Opt+Cmd+Esc) lists it as “(Not Responding)” in red.
- No KDE, Qt-default or GTK-default dialog may appear anywhere: crash reporters, KWallet, file choosers, polkit and network prompts all go through Shelf (KWallet via kwallet-pam).
- Password prompts, low-battery alerts, “Background Items Added” and similar system notices use Golden Gate’s wording and layout from the reference pack.

**Pointer**

- Shake to locate (pointer grows briefly when shaken); pointer size and outline/fill colour settings as in Accessibility > Display.

**Sound**

- Alert volume separate from output volume; “Play user interface sound effects” and “Play feedback when volume is changed” toggles; startup chime option.

### 12.4 States every surface must cover

A surface passes 12.2 only when each of these states has been compared, not just the default one.

| Dimension | States |
| --- | --- |
| Appearance | Light, Dark, Auto switching live |
| Glass slider | Clear, default, Tinted |
| Window | Active, inactive, full screen |
| Control | Normal, hover (where macOS has one), pressed, disabled, focused, default button |
| Accessibility | Reduce Transparency, Increase Contrast, Reduce Motion, Differentiate Without Colour, larger pointer, Zoom (Ctrl+scroll) |
| Accent | All presets including Multicolour, plus custom highlight colour |
| Scale | 1x external display, 2x, fractional 1.25x and 1.5x |
| Content | Empty, first launch, loading, error, offline, very long names, right-to-left text |

### 12.5 Third-party apps: the fair comparison

Firefox, Zen, VS Code and Flatpaks are third-party on a Mac too, so the blind test compares like with like: Firefox on Shelf against Firefox on Golden Gate. The bar for them is the window chrome Shelf controls (traffic lights, corners, shadows, title band, menu bar, Open/Save panels, accent and fonts), not their own UI. GTK4/libadwaita apps are excluded from the blind test because they have no Mac version.

### 12.6 Fidelity backlog (from the 26 Dec audit)

| Gap | Visible difference | Fix |
| --- | --- | --- |
| No usable recordings for banners leaving, Notification Center closing, Control Center tile expanding, Cmd+Tab, stacks, magnification, menu bar hiding, zoom, full screen | Those motions are estimates | Owner records each at the highest frame rate available; tune with `motion-check.py` |
| No dark stills of Control Center and banners; Settings sidebar dark translucency estimated | Dark mode shading unverified | Owner captures dark stills |
| Menu bar overflow chevron | Golden Gate has no chevron; extra status items are simply hidden | Hide overflowed items as Golden Gate does; chevron only as an opt-in setting, off by default |
| Music closes into a Dock tile | Golden Gate Music keeps a running dot and no tile | Fix per 6.8 |
| Wallpaper screen saver dropped | Golden Gate offers wallpapers as screen savers | Restore it |
| No Switch User | Golden Gate has fast user switching in Control Center and the menu bar | Add via SDDM/logind seat switching |
| No right-edge swipe for Notification Center | Gesture missing | Add to `shellgestures` |
| No Definition card in Spotlight | Dictionary results missing | Install a dictd dictionary (WordNet or similar) and add the card |
| No spelling in TextEdit; no tables in rich text | Red underline missing; tables can’t be edited | Hunspell via ShelfKit text engine; tables later |
| Use Stacks, Quick Note hot corner, to-do widget, Focus filters and allowed people, Math Notes | Features missing | 1.1 |
| Control Center slots for AirDrop, Stage Manager, Screen Mirroring | Default layout differs | Keep Golden Gate’s grid geometry; fill the slots with Shelf functions in identical tile style (as Tile Windows does now) |
| Activity Monitor GPU load and Energy | Tabs show less than macOS | Blocked on nouveau exposing counters; label honestly |
| Window drag tiling preview has no blur | Preview pane is plain translucent | Route through `shelf-glass` |
| Pop-up menu rows invisible to screen readers | Accessibility gap, not visual | Qt limitation; track upstream |

### 12.7 Reference pack requirements

Every comparison above depends on the reference pack, so it is part of the spec:

- **Stills:** every surface in sections 5 and 6 in each state of 12.4 that applies, at 2x (Retina) and 1x (external display), PNG, no compression artefacts, same wallpaper as the Shelf capture.
- **Recordings:** every animation in 4.3 and 12.6, at 120 fps where the Mac supports it (60 fps minimum), including one interrupted halfway.
- **Measurements:** written up in `design/reference-pack/web/27/SPEC-*.md` (desktop motion and centre-panel motion exist already); these text files may be tracked, the stills and recordings may not (4.1).
- **Point release:** record the macOS version of each capture; when Apple ships a 27.x that changes a surface, recapture it and re-run that surface’s thresholds.
