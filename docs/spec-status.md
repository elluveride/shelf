# Spec status: IDEA.md against the code

Audit of every requirement in IDEA.md (M0..M6) on branch `gg-spec`, read from the code, not from older notes.
Status: **done**, **partial**, **missing**, **dropped** (deliberately, with the reason). "Owner" = needs hardware,
sudo, an account or a decision. Line numbers are those of the audited commit (4059de2); items finished on this branch
name their test. A second pass (branch `gg-spec2`) closed the rows that name tools/dev/menu-keys.py, cc-tiles.py or
unlock-anim.sh; everything it tried ran in the nested harness, not on the live session.

## Milestone gates

| Gate | Status | What is left |
|---|---|---|
| M0 nouveau+NVK at 200 Hz, tokens, importer, empty session, Hyprland still works | partial | Works on the owner's PC (KWin on NVK, 200 Hz). KWin runs in legacy mode-setting there, not atomic: nouveau hides the atomic ioctl unless booted with `nouveau.atomic=1` (default off in 7.3.7; patches to turn it on for NV50 and newer were posted in August 2026). Not tried: a boot parameter is the owner's call. CI state not checked here; its "no Apple assets" step contradicts the tracked asset folders (.github/workflows/ci.yml:25). There is no Hyprland session on the current install to re-check |
| M1 a full working day with third-party apps | partial | Owner sign-off. The audit's blockers (Cmd+C in terminals, status items, Dock badges and drops) are built on this branch; the keyd part still needs a try with the real keyd |
| M2 side-by-side eye test of menu bar, Dock, Control Center, Spotlight | partial | Owner's eye test. Spotlight's Actions and Clipboard scopes were empty and are filled on this branch |
| M3 all gestures 1:1 at 200 Hz | partial | Code is there and driven by injected gestures (tools/dev/gesture.py:13); needs a touchpad (owner) |
| M4 no KDE UI from any Shelf surface | partial | docs/m4-no-kde-ui.md: open is the KWallet prompt, which Shelf can't replace cleanly; kwallet-pam (owner installs) keeps it from appearing. Preview's alerts are Shelf's own now; its Open panel comes from the portal. Several Settings panes missing |
| M5 Jarvis does 20 scripted tasks with correct confirmations | done (mock) | 42 scripted tasks pass against the mock API and the fake CLI (agent/tests/test_tasks.py:233). Never run against the real model (owner's account) |
| M6 daily-use bar: 14 days, zero shell crashes | missing | Needs the 14 days. Shell RAM (RSS) is still over budget, see "Shell idle RAM" |

## 2 Design target

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Glass material, four layers | done | kwin/effects/glass/glass.cpp, design/tokens.json `glass` | |
| Liquid Glass slider drives every surface | done | shell/Main.qml:35, apps/settings/qml/panes/AppearancePane.qml:13 | |
| One window radius, compositor clips all | done | kwin/effects/glass/glass.cpp:217, decoration/shelfdecoration.cpp:136 | |
| Active / inactive shadows | done | decoration/shelfdecoration.cpp:78 | |
| Unified toolbars, sidebars | done | apps/finder/qml/Toolbar.qml, apps/settings/qml/Toolbar.qml (per app, not one shared component) | |
| Menu glyph allowlist | done | shell/menubar/Menus.js:2 | |
| Wallpaper animates on unlock | done | kwin/effects/glass/unlockanimation.cpp, see 5.9 | |
| Wallpaper screen saver | dropped | Settings says the lock screen is the screen saver (apps/settings/qml/panes/LockScreenPane.qml:35) | |
| HDR highlights (stretch) | missing | apps/settings/qml/panes/DisplaysPane.qml:364 | HDR display |

## 3 Architecture

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| startshelf, plasmashell drop-in, systemd units | done | session/startshelf, session/systemd/, tools/tests/test_session_defaults.py | |
| shelf-switcher as a KWin TabBox | dropped | a shell surface instead (shell/switcher/Switcher.qml:12); same behaviour | |
| shelf-wm script, org.shelf.WindowManager | dropped | done by WindowTracker + shelf-glass + Mission Control (shell/backend/windows.h:79) | |
| KRunner / libtaskmanager / libnotificationmanager | dropped | own backends (apps.cpp, windows.cpp, notifications.cpp) | |
| CI rebuild on every Plasma release | partial | .github/workflows/ci.yml has no schedule and lacks newer build dependencies | owner: Actions minutes |

## 4 Assets and tokens

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| shelf-assets import / check, SHA-256 manifest, fallbacks | done | tools/shelf_assets.py, tools/tests/test_tools.py | |
| Fonts, cursors, symbols, icons, wallpapers, sounds | done | shelfkit/src/assetpaths.cpp | |
| tokens.json is the only source | done | tools/gen-tokens.py `--check`, tools/tests/test_motion.py | |
| GTK 3 theme, libadwaita colours, Kvantum theme | done, off by default | tools/shelf-app-theme, Settings > Appearance > Other Apps; tools/tests/test_app_theme.py (undo restores every byte), a GTK 3 and a Kvantum window looked at in the harness | libadwaita: only the written colours are checked, no such app is installed |
| Flatpak overrides so apps see the theme | partial | read access to the theme folders, set and undone by the same switch | not tried with a Flatpak app |

## 5.1 Menu bar

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Apple menu, app menu, real menus, fallbacks | done | shell/menubar/Menus.js, shell/backend/appmenu.cpp | |
| App menu > About | done | shell/backend/appinfo.cpp, shell/tests/tst_appinfo.cpp | |
| Services submenu | done | shell/menubar/Menus.js `services`: web search or open link, Spotlight, Ask and Write with Jarvis on the selected text; tools/tests/menus.test.mjs, tools/dev/menu-keys.py | other apps can't add their own; an app may leave an old selection behind |
| Help search | done | shell/menubar/MenuPanel.qml:17 | exported menus only |
| Status-item (tray) icons | done | shell/tests/tst_statusitems.cpp; menu opened in the nested harness |  |
| Clock options | done | Settings > Menu Bar > Clock Options…: 24 h, AM/PM, date, day, seconds; tools/tests/clock-format.test.mjs, shell/tests/tst_minuteclock.cpp (no wakeups while seconds are off) | the login and lock screen clocks keep their own format |
| Cmd+drag reorder and remove | done | shell/menubar/BarOrder.js, DragGhost.qml; tools/tests/menubar-order.test.mjs, tools/dev/menubar-drag.py | the clock and Control Center can't be removed; not tried on the live session |
| Overflow chevron | done | shell/menubar/Overflow.js: status items fold behind a chevron, menus that still don't fit into a >> menu, then the app name is cut; an extra whose menu comes late on the bus opens when it arrives (shell/tests/tst_statusitems.cpp); tools/tests/menubar-overflow.test.mjs, tools/dev/menubar-overflow.py (1024 wide, 8 extra items, long menus) | sizes are estimates (macOS has no chevron); not tried on the live session |
| Shown over full-screen apps at the top edge | done | kwin/effects/glass/fullscreenbar.cpp, shell/menubar/FullScreenBar.qml; tools/dev/fullscreen-bar.py (also: never while a game locks the pointer) | not tried on the live session |
| On every display | done | shell/Main.qml:91 | |
| Ctrl+F2 keyboard access | done | shell/backend/shellstate.cpp `FocusMenuBar`; tools/dev/menu-keys.py | takes Ctrl+F2 from KWin's Switch to Desktop 2 (Meta+F2 stays); no Ctrl+F3 for the Dock |

## 5.2 Dock

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Position, magnification, sections, recents, stacks, Trash, auto-hide | done | shell/dock/Dock.qml, shell/tests/tst_docklayout.cpp | |
| Curves and durations measured on composited frames at 200 Hz | done | tools/dev/motion-check.py: menus, Control Center, Notification Center, stacks, HUD, banners, bounce, Genie, Mission Control, Exposé, magnification, also turned round halfway | Spotlight, Jarvis panel and Apps view are measured separately; most durations are estimates, Apple publishes none |
| Launch / attention bounce, minimized tiles | done | shell/dock/DockItem.qml:101 | gg-motion5 |
| Context menu | done | Option: Hide Others and Force Quit; tools/dev/menu-keys.py | |
| Drop a file on an app or on the Trash | done | shell/dock/DockExtras.qml; desktop to Trash dragged in the harness; Exec handling in shell/tests/tst_apps.cpp | drop on an app: only its command line is tested |
| Badges and progress (LauncherEntry) | done | shell/tests/tst_statusitems.cpp |  |
| 200 fps magnification | done | measured live at 200 Hz | |

## 5.3 Windows and switching

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Traffic lights, title band, corners | done | decoration/shelfdecoration.cpp | |
| Green button: full-screen Space | done | kwin/effects/missioncontrol/package/contents/ui/main.qml:126 | |
| Green button: hover tile menu | done | shell/windows/TileMenu.qml, kwin/effects/glass/tilemenu.cpp; tools/dev/tile-menu.py (decorated window and Finder) | Move to <display> not tried with two screens |
| Cmd+Tab with Q / H; Cmd+` | done | shell/backend/shellstate.cpp:178; Down shows that app's windows, minimized ones in a row below, arrows and Return pick one: shell/switcher/Switcher.qml, real keys as keyd sends them in tools/dev/shell-keys-e2e.py | |
| Hide, Hide Others | done | shell/backend/windows.h:80 | |
| Drag to edges with a glass preview | done | kwin/outline/outline.qml, dragged in the harness | translucent pane, no blur behind it |
| Ctrl+Opt+arrows tile | done | shell/backend/shellstate.cpp (tile-left ...); Ctrl+Opt+Left pressed in the harness | owner: refresh /etc/keyd/shelf.conf |

## 5.4 Spotlight

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Centre panels move like macOS 27 (open, results, close, thinking capsule, answer card, Apps) | done | tools/dev/center-motion.py against design/reference-pack/web/27/SPEC-center-panel-motion.md: scale rms 0.2-1.8 %, capsule to card 3-4 % | the card's first 100 ms are up to 37 ms off; not tried on a 200 Hz screen |
| Centre panels look like macOS 27 (tint, blur, rim, shadow) | done (light) | tools/dev/center-shading.py on the desktop of Apple's stills: mean difference 3.7 of 255 levels, shadow within 1 % | dark mode has no Apple still to measure; bright streaks behind a panel are held back for readable text |
| Pill, apps, files, calculator, conversions, web, Ask | done | shell/spotlight/Spotlight.qml | |
| Actions scope | done | tools/tests/spotlight-actions.test.mjs |  |
| Clipboard scope | done | shell/tests/tst_clipboardhistory.cpp; copied and listed in the harness | memory only, 8 hours |
| System Settings results | done | tools/tests/spotlight-actions.test.mjs |  |
| Ranking by usage | done | shell/tests/tst_apps.cpp |  |
| Cmd+C copies, Cmd+Up/Down jumps sections | done | shell/spotlight/Spotlight.qml; keys pressed as keyd sends them: tools/dev/shell-keys-e2e.py | without keyd, KWin keeps Meta+Up/Down for tiling |
| Mic button starts dictation | partial | shell/spotlight/SearchPill.qml | wired, not tried with a microphone |
| Definition card, file preview pane | missing | | a dictionary package |

## 5.5 Control Center

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Grid, Edit Controls, Wi-Fi join, Bluetooth, outputs, Now Playing | done | shell/tests/tst_cclayout.cpp, tst_netmock.cpp | |
| Display brightness | done | shell/backend/brightness.h:6 | DDC access is KWin's |
| No inert tiles | done | every control acts, clicked one by one in tools/dev/cc-tiles.py; tst_cclayout `noDeadControl`. Night Shift, Mission Control, Show Desktop, Mute, Sleep and Screen Recording are new | AirDrop, Stage Manager, Screen Mirroring, Home, timers, Shortcuts, Quick Note, Voice Memo and Recognize Music are gone |
| AirDrop (KDE Connect) | dropped | Continuity is a non-goal; saved layouts get Tile Windows in its place | |

## 5.6 Notifications and widgets

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Server, banners, grouping, actions, per-app options | done | shell/tests/tst_notifications.cpp | |
| Inline reply | done | shell/tests/tst_notifications.cpp; typed and sent in the harness |  |
| Swipe a banner away | done | shell/notifications/Banners.qml; tools/dev/banner-swipe.py | thresholds are estimates; not tried on a real touchpad |
| Widgets and gallery | done | shell/tests/tst_widgets.cpp | no to-do widget |
| Custom Focus modes | done | shell/tests/tst_settings.cpp, tst_notifications.cpp; adding one and switching from Control Center clicked in the harness | allowed people and Focus filters are not offered |

## 5.7 Apps, 5.8 Mission Control

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Apps view, categories | done | shell/apps/AppsView.qml | F4 left to apps on purpose |
| Move to Trash (uninstall) | partial | shell/tests/tst_appremover.cpp; menu, alert and a fake helper clicked in the harness | the step that removes the package: PackageKit or a polkit helper (owner) |
| Mission Control, Exposé, Spaces, full-screen Spaces | done | kwin/effects/missioncontrol | |
| Displays have separate Spaces | done | session/xdg/kwinrc:30 (KWin 6.8 made it possible) | |

## 5.9 Boot, login, lock

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Plymouth, SDDM and lock themes | done | themes/, CTest lock-screen-unlock-flow | |
| Now Playing on the lock screen, notification previews | done | shell/backend/lockfeed.cpp, LockFeed.qml of the lock screen; tst_lockfeed (C++ and QML), tools/dev/lock-feed.py in the greeter's test mode | not tried with a real lock |
| Unlock animation | done | kwin/effects/glass/unlockanimation.cpp plays after KWin has unlocked, the greeter is untouched; tools/dev/unlock-anim.sh (real lock and unlock of a nested KWin with a stand-in greeter) | not seen after a real password |
| Fingerprint | partial | greeter accepts non-interactive authenticators | reader (owner) |

## 5.10 Keyboard, 5.11 pointer

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Cmd layer | done | keyd/base.conf, CTest keyd-base | owner's /etc copy is older |
| Terminals: Cmd+C is copy, not SIGINT | partial | keyd/tests/tst_keydapps.cpp, with a fake keyd | try with the real keyd after an install (owner) |
| Browser and game exceptions | partial | keyd/tests/tst_keydapps.cpp, with a fake keyd | same |
| Gestures | done | kwin/effects/glass/shellgestures.h:2; no right-edge swipe for Notification Center | touchpad (owner) |

## 5.12 Screenshots, 5.13 desktop and HUDs

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Cmd+Shift+3 / 4 / 5, names, sound, thumbnail | done | shell/tests/tst_screenshots.cpp | |
| Screen recording | done | apps/screenshot/src/recorder.cpp; screen, window and area recorded in the harness | microphone and system audio not recorded in a test yet |
| Thumbnail click = Markup, drag = drop anywhere | done | shelfkit/qml/ShelfKit/ThumbnailGestures.qml, used by shell/screenshot/Thumbnail.qml and apps/screenshot/Main.qml; tools/dev/textedit-e2e.py clicks it and drags it into Finder | dropping on a third-party app not tried; the Cmd+Shift+5 one tested with a stub only |
| Files on the desktop | done | shell/tests/tst_desktopfiles.cpp, tools/tests/desktop-layout.test.mjs; select, menu, rename, drag to and from Finder, conflicts, undo and Trash in the harness | no Use Stacks; places snap to a grid |
| Hot corners, HUDs | done | kwin/effects/glass/hotcorners.cpp, shell/hud/Hud.qml | no Quick Note |

## 6 Apps

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Finder: four views, tabs, tags, Get Info, Go to Folder, Trash, Applications | done | apps/finder/tests/tst_finder.cpp | |
| Finder: Connect to Server (Cmd+K) | partial | apps/finder/qml/ConnectServer.qml; sheet and error page in the harness | a real server |
| Finder: spring-loaded folders, dragging tabs | done | apps/finder/qml/Browser.qml (springOver), TabBar.qml; dragged in the harness | |
| Settings panes | partial | apps/settings/qml/Panes.js:4; own name and picture in Users (apps/settings/tests/tst_users.cpp), Software Update runs shelf-update when KWin or Qt is among the updates (tools/tests/test_shelf_update.py) | adding users and passwords need a polkit flow; Startup Disk only shows |
| Settings: x-shelf-settings:// links, search of every label | done | tools/gen-settings-index.py, tools/tests/spotlight-actions.test.mjs | |
| Quick Look | done | apps/quicklook/tests/tst_quicklook.cpp; Space and Cmd+Y in the Open/Save panels: tools/dev/panel-quicklook-e2e.py; Word, Excel and PowerPoint as text, tables and slides, read by a process of its own with limits on memory, time and size (apps/quicklook/src/officereader.h, tools/dev/quicklook-office-e2e.py) | Office pictures, charts, page layout and the old .doc/.xls/.ppt aren't shown |
| Preview | partial | rotate, crop, resize, export, markup, Save, undo; PDF passwords, page order / delete / rotate through qpdf, forms (apps/preview/tests/pdf_test.cpp, pdfwindow_test.cpp, tools/dev/preview-e2e.py); signatures drawn, kept privately, placed (tools/dev/signature-e2e.py); only the pages in sight are drawn: 500 pages open in 0.13 s and 30 MB, were 18 s and 3.7 GB (apps/preview/tests/bigpdf_test.cpp) | the first search in 500 pages takes about a second; multi-select lists, scripts and push buttons in forms |
| Open / Save panels | done | portal/tests/tst_portal.cpp | |
| Terminal | done | konsolepart instead of libvterm (dropped: no gain); tabs, split panes, profiles with settings (apps/terminal/tests/tst_terminal.cpp, tools/dev/terminal-e2e.py) | Cmd+D needs KWin's Peek at Desktop off Meta+D (`shelf-firstrun` prints the command). A system default can't do it: tried with /etc/xdg-style kglobalshortcutsrc, KWin ignores it and writes Meta+D into the user's file |
| Activity Monitor | partial | apps/activity-monitor | GPU history and energy have no data source |
| App Store | partial | Flathub works; apps/appstore/src/packagekitbackend.cpp:15 | PackageKit (owner) |
| TextEdit | done | apps/textedit (tests/tst_document.cpp: the file safety, tst_window.cpp, tools/dev/textedit-e2e.py); default for text through session/xdg/mimeapps.list, below the user's own choice | rich text without pictures and tables (such a file is never saved over by itself); windows, no tabs; no printing, no spelling |
| Archive Utility | done | apps/archive-utility (tests/tst_archive.cpp, tools/dev/archive-e2e.py); Finder's double-click and Compress run it | locked 7z and rar need the package 7zip; rar not tried |
| Calculator | done (Basic, 1.1) | apps/calculator/tests/tst_calcengine.cpp | |

## 7 Jarvis

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Daemon, streaming, spend cap, fast path, tiers, undo, MCP, memory, history | done | agent/tests/ | |
| anthropic SDK | dropped | stdlib HTTPS; a Claude plan through the official CLI is the default | |
| Voice | partial | agent/shelf_agent/voice.py:6, push-to-talk | whisper.cpp, piper and models (owner installs) |
| Wake word | missing | docs/wake-word.md: packages, CPU, privacy | owner decides |
| Screen awareness | done (mock), off by default | agent/shelf_agent/screen.py, agent/tests/test_screen.py; GTK and Qt windows with and without a password field in the harness | not tried with the real model, on a locked screen, or with Firefox/Chromium windows |
| Failure messages, guided setup | done (mock) | agent/tests/test_failures.py, apps/settings/tests/tst_jarvissettings.cpp (setup, closedTerminal) | the real installer and browser sign-in: owner |
| Ask Jarvis on selected text and images | done (mock) | Write with Jarvis everywhere; Ask on selected text from App menu > Services and on Finder files; pictures from Finder and from the screenshot thumbnail's menu, sent only with the question (agent/shelf_agent/pictures.py, tools/dev/jarvis-picture-e2e.py) | the real model hasn't been shown one |

## 8, 9, 11 GPU, packaging, budgets

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| GPU switch, verify, rollback | done | tools/gpu/, docs/rollback.md | |
| Glass quality levels, auto | done | kwin/effects/glass/glass.cpp:829 and `Quality=auto` | |
| Packages, rebuild hook, install.sh, VM harness | done | packaging/arch/shelf/PKGBUILD, tools/vm/ | |
| shelf-firstrun writes settings | dropped | only reports; the Setup Assistant asks instead | |
| Shell idle RAM 250 MB | partial | Nested, two 1080p outputs (tools/dev/shell-perf.sh): fresh 370 -> 289 -> 260 MB RSS (private 119, PSS 150); after every panel was used and 12 min rest 608 -> 368 -> 351 (private 189, PSS 226). Not yet measured live | See "Shell memory: what to measure" |
| Overlay compare tool (50% over the live surface) | partial | tools/dev/compare.py compares images side by side | |

## What is left, most valuable first

1. Shell memory (11): 260 MB RSS fresh against 250. The owner decides on the metric (below); measure it live after the next install.
2. The last step of uninstalling from the Apps view (5.7): the owner decides how packages are removed.
3. The KWallet prompt, the last KDE window (M4): the owner decides on installing kwallet-pam (docs/m4-no-kde-ui.md).
4. Jarvis: wake word, if the owner wants it (docs/wake-word.md).

## Needs the owner

- Install the packages (sudo). /etc/keyd/shelf.conf already matches keyd/base.conf (compared 23 December).
- Cmd+D in Terminal: one line in his own kglobalshortcutsrc; `shelf-firstrun` prints it.
- After that: Cmd+C in a terminal and Cmd+[ in the browser, with the real keyd.
- Eye test for M2; a normal working day for M1; 14 days without a shell crash for M6.
- A touchpad for the 1:1 gestures (M3); an HDR display for HDR.
- Jarvis against the real model on his account (M5): Settings > Jarvis, Install…, Sign In…, then one question; and one with Screen turned on.
- Decisions: CI (its "no Apple assets" step contradicts the tracked asset folders, and rebuilds on each Plasma release
  cost Actions minutes); PackageKit for uninstalling system packages; a dictionary package for Spotlight definitions.

## Shell memory: what to measure (proposal, the owner decides)

RSS counts every shared page in full: of the 260 MB, about 140 are library code and font files that the other Qt apps
and KWin have in memory anyway. Closing the shell would not give them back. The 119 MB that are its own are mostly
outside Shelf's code: Mesa's OpenGL contexts and shaders (one context per window), each render thread's copy of the font
tables, and Qt's QML objects. What Shelf itself wasted is gone: the wallpaper stayed in main memory after it was on the
GPU (9 MB for 1080p, about 32 for a 4K display) and Dock icons were held twice.

Proposal: keep 250 MB, but as **PSS** (shared pages split among the programs using them), after use instead of fresh.
Today: 150 fresh, 226 after use. `private_dirty` (119 / 189) is the stricter reading: what closing the shell would free.

## First launch, empty, error and offline states

`tools/dev/app-states.py` starts every app in these states in a nested session with a throwaway home, light and dark,
and takes a picture of each. Fixed with it: Preview without a document and its alerts, Quick Look for files it can't
read, the App Store without a catalog, Finder's reasons for a folder it can't show (also in column and gallery view),
Settings' sidebar (no results, selected row out of view), About and Jarvis headers, the terminal greeting's white text in
Light, and the disabled zoom button in Light. Preview asks for a PDF's password since the apps round.
