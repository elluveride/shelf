# Spec status: IDEA.md against the code

**Since 26 December 2026 the spec to work from is docs/IDEA2.0.md** (owner). The rows below were checked against the first one,
docs/IDEA.md; what 2.0 adds or changes (section 12 fidelity, 6.8 Music, 4.1 untracked Apple files, menu bar overflow) is not audited yet.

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
| M5 Jarvis does 20 scripted tasks with correct confirmations | done (mock) | agent/tests/test_tasks.py: every consequential tool allowed at least once and refused at least once, refused ones change no byte in the home folder, and the suite fails when the gate is taken out. Never run against the real model (owner's account) |
| M6 daily-use bar: 14 days, zero shell crashes | running | `shelf-record` counts from the journal (also Settings > General > About): 2 of 14 days on 24 December. Budgets: `tools/dev/budgets.sh`, see "Performance budgets" |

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
| Wallpaper screen saver | done, off by default | drawn by the lock screen's greeter (themes/lockscreen/.../saver, docs/screen-saver.md); tools/dev/saver.sh | started by hand it needs the password at once, macOS waits for the grace time |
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
| Items without room | done | hidden without a sign, the leftmost first; Control Center and Settings still show Shelf's own. The chevron is a switch in Settings > Menu Bar, off by default. Menus that don't fit into a >> menu, then the app name is cut: shell/menubar/Overflow.js; tools/tests/menubar-overflow.test.mjs, tools/dev/menubar-items.py (0, 5, 25 extras at 1280 and 1920), tools/dev/menubar-overflow.py (chevron on, 1024 wide), shell/tests/tst_statusitems.cpp | not tried on the live session |
| Shown over full-screen apps at the top edge | done | kwin/effects/glass/fullscreenbar.cpp, shell/menubar/FullScreenBar.qml; tools/dev/fullscreen-bar.py (also: never while a game locks the pointer) | not tried on the live session |
| On every display | done | shell/Main.qml:91 | |
| Ctrl+F2 keyboard access | done | shell/backend/shellstate.cpp `FocusMenuBar`; tools/dev/menu-keys.py | takes Ctrl+F2 from KWin's Switch to Desktop 2 (Meta+F2 stays) |
| Ctrl+F3 to the Dock | done | shell/dock/Dock.qml `focusKeys`; tools/dev/a11y-audit.py, day-e2e.py | takes Ctrl+F3 from KWin's Switch to Desktop 3; the arrow away from the edge opens a tile's menu |
| Music's own menus (the full Golden Gate set) and shortcuts | done | shell/menubar/Menus.js `musicMenus`, ticks from shell/backend/musiclink.h; "Lyrics and Themes…" is `shelf-music --lyrics`; tools/tests/menus.test.mjs, shell/tests/tst_musiclink.cpp, tools/dev/music-app.py (every item and key), music-shell.py | what YouTube Music has nothing for is greyed out; Go To in View is Shelf's own |

## 5.2 Dock

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Position, magnification, sections, recents, stacks, Trash, auto-hide | done | shell/dock/Dock.qml, shell/tests/tst_docklayout.cpp | |
| Curves and durations measured on composited frames at the main screen's rate (239.76 Hz) | done | tools/dev/motion-check.py: menus, Control Center, Notification Center, stacks, HUD, banners, bounce, Genie, Mission Control, Exposé, magnification, also turned round halfway; Cmd+Tab, zoom, full screen, menu bar, magnification, Control Center tile against the measured curve | Spotlight, Jarvis panel and Apps view are measured separately; most durations are estimates, Apple publishes none |
| Menus, Control Center, Notification Center, HUD, windows, sheets and bounce move like macOS 27 | partial | measured from recordings, table of target, before and after: design/reference-pack/web/27/SPEC-desktop-motion.md 18; windows: kwin/effects/windowmotion; Shelf's side tools/dev/motion-check.py | no recording: banners going away, stacks, clearing notifications, anything interrupted (shot list for the owner: SPEC-desktop-motion.md 19). From macOS 26 only: magnification times, menu bar, full screen, Notification Center closing. Over the 2 % of 12.2: menu bar (2.1-2.8 %), Notification Center closing (2.5 %) |
| Menus, Control Center, banners, Dock and window shadows are shaded like macOS 27 | done (light), menus and Dock also dark | tools/dev/desktop-shading.py: mean difference 1 to 4 of 255 levels, shadow below a window within 0.4 % | dark Control Center fitted on a recording: 3.4 levels on average, but 99th percentile 32 (limit 16); no dark banner; the glass bends what is behind it less at the corners than Apple's; Settings' sidebar lets the desktop through at its edge as measured in light (`settings.sidebarThrough`), the dark amount is an estimate |
| Launch / attention bounce, minimized tiles | done | shell/dock/DockItem.qml:101 | gg-motion5 |
| Context menu | done | Option: Hide Others and Force Quit; tools/dev/menu-keys.py | |
| Drop a file on an app or on the Trash | done | shell/dock/DockExtras.qml; desktop to Trash dragged in the harness; Exec handling in shell/tests/tst_apps.cpp | drop on an app: only its command line is tested |
| Badges and progress (LauncherEntry) | done | shell/tests/tst_statusitems.cpp |  |
| Music's Dock menu: song, Play/Pause, Next, Previous | done | shell/menubar/Menus.js `musicDock`; tools/dev/music-shell.py | |
| 200 fps magnification | done | measured live at 200 Hz | |

## 5.3 Windows and switching

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Traffic lights, title band, corners | done | decoration/shelfdecoration.cpp | |
| Green button: full-screen Space | done | kwin/effects/missioncontrol/package/contents/ui/main.qml:126 | |
| Green button: hover tile menu | done | shell/windows/TileMenu.qml, kwin/effects/glass/tilemenu.cpp; tools/dev/tile-menu.py (decorated window and Finder) | Move to <display> not tried with two screens |
| Cmd+Tab with Q / H; Cmd+` | done | shell/backend/shellstate.cpp:178; Down shows that app's windows, minimized ones in a row below, arrows and Return pick one: shell/switcher/Switcher.qml, real keys as keyd sends them in tools/dev/shell-keys-e2e.py | |
| Hide, Hide Others | done | shell/backend/windows.h:80 | |
| Drag to edges with a glass preview | done | kwin/outline/outline.qml, blurred by shelf-glass; tools/dev/tile-preview.py, dark and light | its motion is an estimate |
| Ctrl+Opt+arrows tile | done | shell/backend/shellstate.cpp (tile-left ...); Ctrl+Opt+Left pressed in the harness | owner: refresh /etc/keyd/shelf.conf |

## 5.4 Spotlight

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Centre panels move like macOS 27 (open, results, close, thinking capsule, answer card, Apps) | done | tools/dev/center-motion.py against design/reference-pack/web/27/SPEC-center-panel-motion.md: scale rms 0.2-1.8 %, capsule to card 3-4 % | the card's first 100 ms are up to 37 ms off; not tried on a 200 Hz screen |
| Centre panels look like macOS 27 (tint, blur, rim, shadow) | done (light) | tools/dev/center-shading.py on the desktop of Apple's stills: mean difference 3.7 of 255 levels, shadow within 1 % | dark mode has no Apple still to measure; bright streaks behind a panel are held back for readable text |
| Pill, apps, files, calculator, conversions, web, Ask | done | shell/spotlight/Spotlight.qml; files by name, then by the words in them (shell/tests/tst_filesearch.cpp, tools/dev/day-e2e.py) | words inside a file are found once Baloo has read it, which it does when the computer is idle |
| Actions scope | done | tools/tests/spotlight-actions.test.mjs |  |
| Clipboard scope | done | shell/tests/tst_clipboardhistory.cpp; copied and listed in the harness | memory only, 8 hours |
| System Settings results | done | tools/tests/spotlight-actions.test.mjs |  |
| Ranking by usage | done | shell/tests/tst_apps.cpp |  |
| Cmd+C copies, Cmd+Up/Down jumps sections | done | shell/spotlight/Spotlight.qml; keys pressed as keyd sends them: tools/dev/shell-keys-e2e.py | without keyd, KWin keeps Meta+Up/Down for tiling |
| Mic button starts dictation | partial | shell/spotlight/SearchPill.qml | wired, not tried with a microphone |
| File preview beside the results (Space, Cmd+Y) | done | shell/spotlight/FilePreviewPane.qml, shell/tests/tst_filepreview.cpp (read on its own thread; only the last answer is shown), tools/dev/apps-round-e2e.py; stays above the Dock at 1440x900, 1280x720 and 1024x600 |  |
| Definition card | done | shell/backend/dictionary.cpp (indexed file from Open English WordNet 2026 Plus, CC BY 4.0, data/dictionary; no network), shell/spotlight/DefinitionCard.qml; shell/tests/tst_dictionary.cpp, tools/dev/users-e2e.sh | the WordNet data has no entry for some everyday words ("the", "app", "selfie"); no still of 27 shows the card in Spotlight, so its sizes are estimates |

## 5.5 Control Center

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Grid, Edit Controls, Wi-Fi join, Bluetooth, outputs, Now Playing | done | shell/tests/tst_cclayout.cpp, tst_netmock.cpp | |
| Display brightness | done | shell/backend/brightness.h:6 | DDC access is KWin's |
| No inert tiles | done | every control acts, clicked one by one in tools/dev/cc-tiles.py; tst_cclayout `noDeadControl`. Night Shift, Mission Control, Show Desktop, Mute, Sleep and Screen Recording are new | AirDrop, Stage Manager, Screen Mirroring, Home, timers, Shortcuts, Quick Note, Voice Memo and Recognize Music are gone |
| Now Playing: which player, artwork, opened up with progress and seeking | done | shell/backend/nowplaying.h: Music is told from an ordinary Zen by its profile (bus name, else the sandbox's command line), artwork is copied as it arrives, position only while shown; tst_nowplaying, tools/dev/music-shell.py, and real Zen twice at the same time in tools/dev/music-zen.sh | the opened-up module's sizes are estimates (no macOS 27 still of it) |
| Player keys (play/pause, next, previous, stop) | done | shell/backend/shellstate.cpp: registered as Plasma's "mediacontrol", so nobody else gets them and they work while the screen is locked; tools/dev/music-shell.py, lock-media-keys.py | not tried with the owner's keyboard; Stop pauses a browser player, which would leave the bus otherwise |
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
| Now Playing on the lock screen (with progress and seeking), notification previews | done | shell/backend/lockfeed.cpp, LockFeed.qml of the lock screen; tst_lockfeed (C++ and QML), tools/dev/lock-feed.py in the greeter's test mode | not tried with a real lock |
| Unlock animation | done | kwin/effects/glass/unlockanimation.cpp plays after KWin has unlocked, the greeter is untouched; tools/dev/unlock-anim.sh (real lock and unlock of a nested KWin with a stand-in greeter) | not seen after a real password |
| Fingerprint | partial | greeter accepts non-interactive authenticators | reader (owner) |

## 5.10 Keyboard, 5.11 pointer

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Cmd layer | done | keyd/base.conf, CTest keyd-base | owner's /etc copy is older |
| Terminals: Cmd+C is copy, not SIGINT | partial | keyd/tests/tst_keydapps.cpp, with a fake keyd | try with the real keyd after an install (owner) |
| Browser and game exceptions | partial | keyd/tests/tst_keydapps.cpp, with a fake keyd | same |
| Gestures | done | kwin/effects/glass/shellgestures.h:2; two fingers from the right edge for Notification Center can't be done cleanly, see "Windows, pointer and sound" | touchpad (owner) |
| Accent popover, spelling underline, smart quotes, dashes and capitals (2.0, 12.3) | done | docs/typing.md; CTest shelfkit-typing, textedit-typing; tools/dev/typing-e2e.py with real keys in TextEdit, Settings, Jarvis, Finder and Spotlight; off in passwords, code and Terminal | look and order of the accents are estimates: no reference shows them |
| Emacs keys on physical Ctrl (2.0, 12.3) | partial | shelfkit/typing/typing.cpp, keyd/apps.conf, keyd/tests/tst_keydapps.cpp; typing-e2e.py sends the chord keyd makes | only with shelf-keyd-appd enabled (owner), else Ctrl+A is Select All like Cmd+A; Spotlight and the shell's panels too; try with the real keyd |
| Emoji & Symbols viewer, Ctrl+Cmd+Space (2.0, 12.3) | done | docs/emoji.md; shell/emoji, shell/backend/emojipicker.cpp; CTest shell-emoji; tools/dev/emoji-e2e.py: TextEdit, Settings, Spotlight, Terminal, GTK, Qt | look is an estimate: no reference shows it; names in English only; Edit > Emoji & Symbols only in TextEdit |
| Accents in third-party apps | partial | tools/input-method, docs/input-method.md | prototype, not built or shipped: KWin puts the popover in the wrong place and a hang blocks typing |

## Windows, pointer and sound (IDEA2.0 12.3)

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Hung apps: wait cursor, "(Not Responding)" in red in Force Quit, live | done | kwin/effects/glass/hungwatch.cpp, shell/session/ForceQuit.qml; tools/dev/hung-apps.py, Wayland and X11 | the red on a selected row is an estimate |
| Shake to locate | done | KWin's shakecursor, values in design/tokens.json; tools/dev/shake-pointer.py: not by fast crossing, circles, a drag or a game that locks the pointer | size and time are estimates; not tried with a real mouse |
| Pointer size, outline and fill colour | done | apps/settings/src/pointertheme.cpp (a recoloured copy of the theme); tools/dev/pointer-settings.py | ten colours, no colour panel |
| Alert volume, interface sounds, volume feedback, start-up sound | done | tools/dev/sound-settings.py (stand-in player) | |
| Resize band outside the edge, cascade, snapping, slow Genie with Shift | done | tools/dev/window-habits.py | |
| Opt+Cmd+W, Opt+Cmd+M, and the same with Option in the menus | done | shell/backend/windows.cpp `closeAllOfActive`, `minimizeAllOfActive`; tools/dev/window-habits.py, controls-e2e.py windows: two unsaved drafts each ask, twice, and keep their text | Music's Opt+Cmd+M only sends `miniPlayerRequested` (gg-musicapp) |
| Dot in the close light, Cmd+D for the button that doesn't save | done | decoration/shelfdecoration.cpp, apps/common/widgets/alert.cpp; tools/dev/unsaved-dot.py (TextEdit) | Preview's own lights not seen in the harness; the dot's size is an estimate |
| Double-click an edge: only that edge goes to the screen's | partial | KWin maximizes in that direction, so the opposite edge moves too | own resize code in KWin |
| Opt-resize from the centre, Shift-resize keeps the proportions | missing | tools/dev/window-habits.py prints it | KWin's interactive resize has no such mode |
| Proxy icon, Cmd+click on the title, rename from the title | missing | | decoration and apps together |

Two fingers from the right edge of the touchpad: libinput reports them as scrolling, and KWin passes on the distance, the direction and
where the *pointer* is, never where the fingers are (`PointerAxisEvent`; swipes start at three fingers, and those and holds carry only
a finger count). Any sideways scroll would look the same. It would take raw touchpad events or a patched KWin, so it isn't built.

## Controls, lists, scrolling, menus (IDEA2.0 12.3, 12.4)

Tests: "e2e x" = `tools/dev/controls-e2e.py <light|dark> x` (real pointer, wheel, touchpad and keys, nested); "menulist" and "scroll" =
CTest shelfkit-menulist, shelfkit-scroll. Before = what 5ef0cc6 did.

| Requirement | Before | Now | Where, test | Not done |
|---|---|---|---|---|
| Push buttons: no hover, darker when pressed | right | done | menulist `pushButton` | |
| Default button accent-filled, Return, Esc | right | done | tools/dev/a11y-audit.py; without accent behind another window: menulist `inactiveWindow` | alerts of the net and polkit agents and the portal changed in code, not seen inactive |
| Pop-up button: current item over the button | long lists wrong | done | Settings' PopupButton; menulist `currentItemOverTheButton`, e2e settings | combo boxes in Preview, TextEdit and Terminal's settings are Qt's |
| Switches, checkboxes, segments animate | switch only | done | apps/settings/qml/controls | seen, no test of the curve; Qt Widgets segments jump |
| Focus ring closes in | jumped | done | menulist `focusRingClosesIn` | "only with Keyboard Navigation": that switch in Settings > Keyboard is fixed to on |
| Inactive windows: grey selections, sliders, switches, no accent button | selections only | done | `control.accentInactive` (estimate); menulist `inactiveWindow`, e2e inactive | Calculator's orange keys keep their colour |
| Help tags: a delay, then at once between neighbours | always the delay | done in ShelfKit | HelpTag.qml; menulist `helpTags` | Qt Widgets apps use Qt's tooltips; Finder's toolbar has none |
| Rounded selection, accent or grey, typing selects | right | done | e2e finder, inactive | |
| Sidebar sections fold on the header's chevron | missing | done in Finder, Jarvis | SectionChevron.qml; e2e finder; remembered in finder.json | Jarvis: not remembered, not tested. Settings and App Store have no headers |
| One overlay scroll bar: comes, fades, widens | two QML ones, Qt's in Widgets | done | shelfkit/src/scrollcore.h behind Scroller.qml and overlayscroll.h; scroll, e2e scroll (9 views in 7 apps, Quick Look and Settings), e2e bar | colours, widths and times are estimates. Not Jarvis, Calculator, setup, portal or shell panels one by one: same Scroller, load tests only |
| Automatically / When scrolling / Always, in open apps | shown, dead | done | shell.conf [Scroll]; tst_settings `scrollBars`, e2e settings | third-party apps draw their own |
| Click: page or spot, Option the other | missing | done | scroll, e2e bar | |
| Momentum and rubber band for touchpads, a wheel stops dead | wrong | done | scroll, e2e scroll | Terminal moves by lines and doesn't stretch. Not tried with a real touchpad |
| Menus open on press; drag and release chooses | click only | done | menu bar, Dock, desktop, status items, Finder, pop-ups; e2e menus, finder, menulist `pressDragRelease` | Dock, desktop and status items not tried one by one |
| Hovering moves between open menus | right | done | e2e menus | |
| Safe triangle | missing | done | MenuAim.qml; e2e submenu, menulist `aim` | the wait is an estimate |
| One blink | right | done | CTest shelfkit-menublink | |
| Option swaps items in place | Force Quit, Hide Others | done | Menus.js `withAlternates`; menus.test.mjs, e2e menus | System Information opens Settings > About: Shelf has no such app |
| Typing selects by name | first letter | done | MenuTyping.qml; menulist `typing`, e2e menus, finder | |
| Arrows in long menus | missing | done | MenuArrow.qml; menulist `longMenuHasArrows`, e2e longmenu | |
| Shortcut column; context menus keep inside the screen | right | done | e2e finder; menus in tools/dev/menu-keys.py | |

Frame times at 240 Hz, 95th percentile, nested, two runs each, before -> now: Finder's list touchpad 4.17 -> 4.17 ms, wheel 4.17 -> 4.17;
Settings 4.17 -> 4.17 and 4.17 -> 4.17; TextEdit touchpad 4.17 -> 4.17, wheel 41.7 (it jumped once a notch) -> 4.17. A menu fading away has two or three
frames: at most one of them late, before and now (`e2e frames`).

## 5.12 Screenshots, 5.13 desktop and HUDs

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Cmd+Shift+3 / 4 / 5, names, sound, thumbnail | done | shell/tests/tst_screenshots.cpp; tools/dev/screenshot-e2e.py: every mode, frame, handle and option of the toolbar by real clicks; mode, timer and thumbnail are kept | |
| Screen recording | done | apps/screenshot/src/recorder.cpp; screen, window and area recorded in the harness | microphone and system audio not recorded in a test yet |
| Thumbnail click = Markup, drag = drop anywhere | done | shelfkit/qml/ShelfKit/ThumbnailGestures.qml, used by shell/screenshot/Thumbnail.qml and apps/screenshot/Main.qml; tools/dev/textedit-e2e.py clicks it and drags it into Finder | dropping on a third-party app not tried; the Cmd+Shift+5 one tested with a stub only |
| Files on the desktop | done | shell/tests/tst_desktopfiles.cpp, tools/tests/desktop-layout.test.mjs; select, menu, rename, drag to and from Finder, conflicts, undo and Trash in the harness | no Use Stacks; places snap to a grid |
| Hot corners (Start Screen Saver too), HUDs | done | kwin/effects/glass/hotcorners.cpp, shell/hud/Hud.qml | no Quick Note |

## 6 Apps

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Finder: four views, tabs, tags, Get Info, Go to Folder, Trash, Applications | done | apps/finder/tests/tst_finder.cpp | |
| Finder: Connect to Server (Cmd+K) | partial | apps/finder/qml/ConnectServer.qml; sheet and error page in the harness | a real server |
| Finder: groups, sort, icon size and folder sizes per folder, tags in every view, Rename Items, New Folder with Selection, aliases, Delete Immediately, Get Summary Info, preview pane, Recent Folders, Redo, Clean Up (By), Hide Sidebar, Smart Folders, Finder Help | done | apps/finder/tests/tst_finder.cpp (batchRenaming: all or none, never over a file; redo: a taken name is never overwritten, undone copies come back from the Trash), tools/dev/apps-round-e2e.py | tags have the seven colours only; changes deep inside a folder don't update its size until it is opened again |
| Finder: spring-loaded folders, dragging tabs | done | apps/finder/qml/Browser.qml (springOver), TabBar.qml; dragged in the harness | |
| Settings panes | partial | apps/settings/qml/Panes.js:4; Users adds and deletes accounts, changes passwords and account types through AccountsService and polkit, and refuses anything that hits the last administrator, yourself or somebody logged in (apps/settings/tests/tst_users.cpp, tools/dev/users-e2e.sh, all against stand-ins), Software Update runs shelf-update when KWin or Qt is among the updates (tools/tests/test_shelf_update.py) | a try with the real AccountsService (owner); automatic login only shows: AccountsService can't set it for SDDM; groups can't be edited; Startup Disk only shows |
| Settings: x-shelf-settings:// links, search of every label | done | tools/gen-settings-index.py, tools/tests/spotlight-actions.test.mjs | |
| Every control in Settings, App Store and Screenshot does something or says why not | done | tools/dev/click-round.sh clicks each one with a real pointer in the harness and notes texts, files, D-Bus calls and commands that changed; CLICK_BARE=1 is a PC without Wi-Fi, Bluetooth and battery | the App Store against real Flathub and PackageKit; what a command does after it was started |
| Quick Look | done | apps/quicklook/tests/tst_quicklook.cpp; Space and Cmd+Y in the Open/Save panels: tools/dev/panel-quicklook-e2e.py; Word, Excel and PowerPoint as text, tables and slides, read by a process of its own with limits on memory, time and size (apps/quicklook/src/officereader.h, tools/dev/quicklook-office-e2e.py) | Office pictures, charts, page layout and the old .doc/.xls/.ppt aren't shown |
| Preview | partial | rotate, crop, resize, export, markup, Save, undo; PDF passwords, page order / delete / rotate through qpdf, forms (apps/preview/tests/pdf_test.cpp, pdfwindow_test.cpp, tools/dev/preview-e2e.py); signatures drawn, kept privately, placed (tools/dev/signature-e2e.py); only the pages in sight are drawn: 500 pages open in 0.13 s and 30 MB, were 18 s and 3.7 GB; pages ahead are drawn and words looked for on a thread of their own (src/pdfworker.h): a page turn takes 5 ms, results come in while one reads; printing with the shared print sheet (apps/preview/tests/bigpdf_test.cpp, pdf_test.cpp `printing`) | nothing printed on a real printer yet; multi-select lists, scripts and push buttons in forms |
| Open / Save panels | done | portal/tests/tst_portal.cpp | |
| Terminal | done | konsolepart instead of libvterm (dropped: no gain); tabs, split panes, profiles with settings (apps/terminal/tests/tst_terminal.cpp, tools/dev/terminal-e2e.py) | Cmd+D needs KWin's Peek at Desktop off Meta+D (`shelf-firstrun` prints the command). A system default can't do it: tried with /etc/xdg-style kglobalshortcutsrc, KWin ignores it and writes Meta+D into the user's file |
| Activity Monitor | partial | apps/activity-monitor; GPU History shows the graphics memory in use, asked from nouveau (src/gpumemory.h) | nouveau tells neither how busy the GPU is nor what a process uses; energy has no data source |
| App Store | partial | Flathub works; apps/appstore/src/packagekitbackend.cpp:15 | PackageKit (owner) |
| TextEdit | done | apps/textedit (tests/tst_document.cpp: the file safety, tst_window.cpp, tools/dev/textedit-e2e.py); default for text through session/xdg/mimeapps.list, below the user's own choice | rich text without tables (such a file is never saved over by itself); pictures are kept byte for byte, kinds that can't be drawn (WMF) too; tabs and a print sheet with PDF (apps/common/widgets/doctabs.h, printsheet.h), not tried with a real printer |
| Archive Utility | done | apps/archive-utility (tests/tst_archive.cpp, tools/dev/archive-e2e.py); Finder's double-click and Compress run it | locked 7z and rar need the package 7zip; rar not tried |
| Music: the window after Golden Gate's picture (6.8): sidebar, player capsule, title, find field | done | session/music/userContent.css, companion/page.js; measured in design/reference-pack/web/27/SPEC-music.md and compared by tools/dev/music-reference.py; tools/dev/music-page.py clicks every control; tools/tests/test_music_page.py | only tried signed out: the account, real playlists, Made for You and Like need the owner's look. Dark look and everything while a song plays are estimates (no macOS 27 picture) |
| Music: Lyrics and Up Next as a pane, full player | done | companion/page.js, tools/dev/music-page.py (both player bars, both page layouts, 1123 to 720 px) | pane 320 px wide is an estimate; not measured at 240 Hz |
| Music: YouTube Music in Zen, Better Lyrics | done | tools/tests/test_shelf_music.py; docs/music.md | closing leaves the Dock's dot and no tile, MiniPlayer, song banner (off by default): tools/dev/music-app.py, also locked, crashed and logged out while closed. MiniPlayer sizes are estimates; not tried on two displays or with keyd |
| Calculator: Basic, Scientific, Programmer | done | apps/calculator/tests: tst_calcengine.cpp and tst_progengine.cpp against values from mpmath and Python fractions (oracle.py); decimals are exact fractions, functions 256-bit; tools/dev/apps-round-e2e.py | Math Notes and Convert; layout compared with stills only |
| Calculator: Convert | done | apps/calculator/tests/tst_converter.cpp against convert_oracle.py; `apps-round-e2e.py convert` | 15 categories, exact fractions. Currency: daily rates of the European Central Bank, no key, fetched only when it is chosen; offline it says so and offers Try Again. Row sizes are estimates: the reference shows only the menu entry |
| Calculator: Math Notes | missing | - | no reference shows how it looks |
| Menus of the apps without a menu bar of their own | done | shell/menubar/Menus.js `own`: only what the app does, each chord held against its source (tools/tests/menus.test.mjs) | |

## 7 Jarvis

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Daemon, streaming, spend cap, fast path, tiers, undo, MCP, memory, history | done | agent/tests/ | |
| anthropic SDK | dropped | stdlib HTTPS; a Claude plan through the official CLI is the default | |
| Voice | partial | agent/shelf_agent/voice.py:6, push-to-talk | whisper.cpp, piper and models (owner installs) |
| Wake word | missing | docs/wake-word.md: packages, CPU, privacy | owner decides |
| Screen awareness | done (mock), off by default | agent/shelf_agent/screen.py, agent/tests/test_screen.py; GTK and Qt windows with and without a password field in the harness | not tried with the real model, on a locked screen, or with Firefox/Chromium windows |
| Failure messages, guided setup | done (mock) | agent/tests/test_failures.py, apps/settings/tests/tst_jarvissettings.cpp (setup, closedTerminal) | the real installer and browser sign-in: owner |
| Ask Jarvis on selected text and images | done (mock) | Write with Jarvis everywhere; Ask on selected text from App menu > Services and on Finder files; pictures from Finder and from the screenshot thumbnail's menu, sent only with the question (agent/shelf_agent/pictures.py, tools/dev/jarvis-picture-e2e.py); WebP too, through libwebp (jarvis-app-flow) | the real model hasn't been shown one |

## 8, 9, 11 GPU, packaging, budgets

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| GPU switch, verify, rollback | done | tools/gpu/, docs/rollback.md | |
| Glass quality levels, auto | done | kwin/effects/glass/glass.cpp:829 and `Quality=auto` | |
| Packages, rebuild hook, install.sh | done | packaging/arch/shelf/PKGBUILD; tools/tests/test_install.py runs all of install.sh in a bubblewrap root with fake pacman and systemctl. The VM (tools/vm) was not used: qemu isn't installed | a real fresh install |
| Rollback | done (fakes) | `shelf-update --rollback`, `--status`, `--install`, `--keep` (tools/tests/test_shelf_update.py), docs/rollback.md (commands checked by test_rollback_doc.py) | one try on the real PC |
| CI | written, never run | .github/workflows/ci.yml, tools/check-assets.sh; the weekly run is commented out | owner: Actions minutes |
| After sleep | done (nested) | shell/backend/wakewatch.h, glass redraws on KWin's `awoke`, Jarvis timers on the boot clock; tools/dev/resume-check.py. Sleep asks first after one that hung and tells about one that was refused: tools/dev/sleep-ui.py | real sleep: the one try in the journal (8 December) hung in systemd's second attempt, S3 itself was never reached. [sleep.md](sleep.md): the setting against that and a test, both the owner's |
| The clock is set after login | done (nested) | `ClockWatch` in shell/backend/minuteclock.h; tools/dev/clock-jump.py: 7 h forward and back. Until this build QML and C++ each had their own `ShellSettings`, clipboard and weather, so the refresh after sleep missed what is on screen (tools/tests/test_singletons.py) | the cause, Windows' clock in local time: [clock.md](clock.md), owner's choice |
| "Too many open files" (9 December) | done | `bluetoothctl` hung on its open input and a new one was started every 10 s; fixed the same day (747489c). tools/dev/fd-watch.py: 120 rounds in 22 minutes, 222 open files from the first to the last count | KWin's can't be counted without root |
| User switching | done (stand-ins) | shell/backend/userswitch.h: locks first, then SDDM's SwitchToGreeter, or logind when a login window is already open; menu bar, Apple menu, Control Center, Spotlight, lock screen, only with a second user; shell/tests/tst_userswitch.cpp, tools/dev/users-e2e.sh | a real second login (owner): two sessions on NVK, and coming back; SDDM can't be told which user to show |
| shelf-firstrun writes settings | dropped | only reports; the Setup Assistant asks instead | |
| Shell idle RAM 250 MB | done in PSS (nested), RSS at rest | Like the owner's desk (tools/dev/shell-perf.sh, PERF_REAL=1): a few minutes after login 365 -> 282 MB RSS, after a rest 354 -> 290 (his r355 measured live: 370 and 358) | Not yet measured live with this build; over 250 after a day with every panel (382, PSS 263). See "Shell memory" |
| Overlay compare tool (50% over the live surface) | done | tools/overlay (`shelf-overlay STILL`): opacity, nudge by device pixel, scale, difference with amplification and a figure, blink; takes neither pointer nor keyboard (its panel only with Keys on), stays above Shelf's panels; tst_overlay. Side by side: tools/dev/compare.py | difference mode needs KWin's screenshot permission (its installed .desktop file), else it shows live grey |

## What is left, most valuable first

Order (owner, 26 December): the spec first; memory only at the very end.

1. Login to usable desktop (11.1): done on the first real login with the early start, 2.16 s on r583 (26 December, one login), budget 3 s.
   Before: 2.9 s on r484, 3.1 s on r545.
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
  cost Actions minutes); PackageKit for uninstalling system packages.

## Performance budgets

**26 December, at the owner's new main screen's size and rate** (1920x1080 at 239.76 Hz, so 4.17 ms a frame; nested, load 3-6, branch gg-motion3). The table further
down is from the 200 Hz screen. p95 = 4.17 ms on every surface except Mission Control:

| Surface, 10 windows behind it | p95 | dropped frames (two runs) |
|---|---|---|
| Mission Control | 4.17 and 8.34 ms: **misses** | 1.2 and 9.2 % |
| Control Center | 4.17 ms | 2.0 and 2.3 % |
| Control Center tile opening up | 4.17 ms | 2.1 and 2.1 % |
| Notification Center | 4.17 ms | 1.9 and 1.6 % |
| Window zoom | 4.17 ms | 1.4 and 1.0 % |
| Dock magnification | 4.17 ms | 0.6 and 0.7 % |
| Full screen | 4.17 ms | 0.5 and 0.3 % |
| Menu bar over full screen | 4.17 ms | 0.7 and 0 % |
| Banner | 4.17 ms | 0.3 and 0 % |
| Cmd+Tab | 4.17 ms | 0.4 % (one run) |
| Spaces, Dock stack | 4.17 ms | 0 % |

Mission Control: in four more runs 2 to 4 of 7 rounds were at 8.34 ms, with the installed r545 as often as with this branch. In Control Center, its tile and Notification
Center the late frames are the first one or two after the surface appears. The limit of 0 dropped frames is met by Spaces and stacks only.

`tools/dev/budgets.sh <build> <out>`, 24 December. Nested = a private KWin on the RTX 3060, 2560x1440 at 200 Hz, virtual output.
Live = read from the owner's running session and journal, which is still r396. Mock = without model and network.

| Budget (11.1) | Limit | r396 | this branch | Where |
|---|---|---|---|---|
| Frame time, 10 windows, Dock magnification (p95) | 5 ms | 5.0 ms | 5.0 ms | nested |
| dropped frames | 0 % | 0.4 % | 0.0 % | nested |
| Frame time, 10 windows, Mission Control (p95) | 5 ms | 5.0 ms | 5.0 ms | nested |
| dropped frames, once it moves | 0 % | 0.7 % | 0.0 % | nested |
| first frame: view built, nothing moves yet |  | 15 ms | 15 ms | nested |
| Frame time, 10 windows, Spaces (p95) | 5 ms | 5.0 ms | 5.0 ms | nested |
| dropped frames | 0 % | 0.0 % | 0.0 % | nested |
| Glass, GPU time per frame (worst surface) | 1.5 ms | 0.5 ms | 0.3 ms | nested |
| shelf-shell idle memory (PSS) | 250 MB | 114 MB | 115 MB | nested |
| shelf-shell idle CPU | 1 % | 0.0 % | 0.0 % | nested |
| Spotlight on screen after Cmd+Space (median) | 80 ms | 11 ms | 12 ms | nested |
| shelf-shell memory in use (PSS) | 250 MB | 172 MB | after the next install | live |
| shelf-shell CPU over the whole session | 1 % | 0.3 % | after the next install | live |
| Whole Shelf session (PSS) | 1434 MB | 697 MB | after the next install | live |
| Login to usable desktop (median) | 3 s | 3.5 s | after the next install | live |
| Jarvis fast path, answer | 300 ms | 2.7 ms | 2.7 ms | mock |
| Jarvis first word, own share | 1500 ms | 2.5 ms | 2.5 ms | mock |

- **Login.** The splash waited a fixed 0.4 s for the wallpaper; it now goes when the picture is drawn. `shelf-firstrun` runs beside
  the start-up instead of before it. Without an asset pack it held up the first login for 74 s (PNG "optimize"). Expected about
  3.1 s with that.
- **Login, second round.** The shell and KWin start together, and KWin answers no program for 0.7 s. The shell now loads the
  graphics driver and the fonts in that time (shell/backend/prewarm.cpp) instead of after it; shortcuts, colours, brightness and the
  weather's request (40 ms of certificates) wait for the first frames (startup.h); Mission Control decodes its pictures 3 s later.
  Nested, from KWin's start to desktop, menu bar and Dock drawn (tools/dev/login-bench.sh, median of 7): r396 1656 ms, before this
  round 1699, now 1351; KWin's part 747 -> 678 comes on top. Expected about 2.8 s at the real login; not measured there.
- **Login, third round (26 December).** The real logins, ms after the password (`budgets.sh <build> <out> live` prints this for the last five;
  "outputs" is KWin's line about legacy mode, "QML" the first sign of the shell drawing):

  | | session script | KWin starts | KWin's main() | outputs | QML | splash gone |
  |---|---|---|---|---|---|---|
  | before r484 (22 to 25 December), median of 9 | 84 | 595 | 747 | 1219 | 2113 | 3501 |
  | r484, one | 76 | 567 | 728 | 1181 | 1874 | 2877 |
  | r545, one | 87 | 572 | 731 | 1214 | 2026 | 3099 |

  r545 wasn't slower than r484: taking turns 13 times in the whole-session bench the difference is -20 ± 63 ms, and 7218891..036d09e changes
  nothing on the way. The 0.2 s lie inside KWin and the splash, and logins of one build differ by as much.
  What was done, measured with `tools/dev/login-session.py` (SDDM's script, startshelf, startplasma, KWin, KDE's services and the shell in
  a private systemd user manager; median of 9, taking turns, from the session script to the desktop with its wallpaper):

  | ms after the session script | r545 | now |
  |---|---|---|
  | KWin starts | 373 | 120 |
  | shell starts | 415 | 186 |
  | shell: all surfaces built | 1859 | 1371 |
  | desktop, menu bar and Dock drawn on both displays | 2197 | 1727 |
  | desktop (r545: splash gone) | 2538 | 1751 |

  - `startshelf` starts KWin and the shell itself; startplasma, which reloads systemd first (0.1 s) and waits for systemd-localed (0.06 s),
    finds them running. Anything out of the ordinary (first login, new look, another look or formats, own env scripts, a KWin that is still
    there or doesn't come up) goes Plasma's way as before. `SHELF_EARLY_KWIN=0` in ~/.bash_profile turns it off.
  - KWin's 0.45 s "in the drm backend" aren't the display hardware. It loads Mesa twice (llvmpipe for /dev/udmabuf, then zink) and opens a
    Vulkan device, which only copies between graphics cards. With one card startshelf sets KWIN_DISABLE_VULKAN=1: about 0.25 s in the bench.
    llvmpipe (about 0.15 s) can't be left out without changing KWin.
  - No splash (`plasma-ksplash.service.d/shelf.conf`): a second Qt Quick program that loaded driver and wallpaper at the moment the shell
    did, and whose end came 0.2 s after the desktop. The screen stays black until the whole desktop appears.
  - What waits for the desktop (shortcuts, colours: 0.1 s) no longer runs before the frame with the wallpaper.
  - Tried and left out: decoding the wallpaper before KWin answers (nothing measurable). Left: each of the six surfaces makes its own
    graphics context, one after the other, about 55 ms each; Plasma's platform theme loads 40 libraries, about 50 ms.
  - KDE's part that stays: startplasma (environment, look, systemd), kded (global menu, colours for GTK, displays), ksmserver (logging out).
    None of it holds up the desktop any more.
  - Found on the way: after a logout SHELF_SESSION stayed in the user manager (startplasma puts back the environment it found), so a
    Plasma session after it had no desktop. startshelf now clears up after startplasma. And a logout while the splash was up was refused.
  - Safety: `login-session.py <out> cases <prefix>`: KWin or the shell failing, hanging or crashing, leftovers of an earlier session, and a
    login ended halfway; each with a logout and a second login. start-stress.py --runs 4 has the shell's own cases.
  - Every login leaves one line in the journal (`login: desktop after … ms (…)`, shell/backend/loginlog.h).
  - Expected at the real login: 2.2 to 2.6 s. **Not measured there**: the bench has no password, no logind, no greeter handing over the
    display and no real monitors.
- **Mission Control.** The Spaces bar was built in the first frame that moves. The first frame of all, which builds the view
  while nothing moves yet, takes 15 ms and has its own line.
- Other programs on the graphics card spoil the frame figures (up to 100 % dropped was seen), so each is the median of seven rounds.
- KWin's memory is its RSS, because the kernel hides the rest: the session's real figure is lower.

## Shell memory: what to measure, and what costs it

MB, two 1080p outputs, the owner's settings, widgets and wallpaper, one shell at a time, same command for both builds:

| State | RSS | PSS | private dirty |
|---|---|---|---|
| fresh, nothing opened | 290 -> 243 | 168 -> 133 | 132 -> 107 |
| apps running, six panels used (minutes after a login) | 365 -> 282 | 217 -> 166 | 187 -> 143 |
| the same 11 min later | 307 -> 257 | 172 -> 145 | 146 -> 118 |
| every panel opened once, all still kept | 575 -> 378 | 375 -> 266 | 334 -> 236 |
| the same 12 min later | 354 -> 290 | 214 -> 184 | 181 -> 148 |

The installed r355 on the real desktop: 370 / 235 / 189 two minutes after login, 358 / 210 / 178 three hours later. The
harness said 260 because it only measured a desktop nobody had touched: a panel that was opened stays ready for ten
minutes with its render thread, OpenGL context, shaders and fonts. The real wallpaper, icons and settings add about 20.
`PERF_REAL=1 tools/dev/shell-perf.sh <prefix> <out> desk` is the comparable run; `tools/dev/smaps-diff.py` compares its
snapshots with /proc/<pid>/smaps of the installed shell.

What took it (heap profile, every panel open: 282 MB) and what was done:

- **Font faces, 90.** Every render thread opens the SF Pro faces it draws, and FreeType copied 36,000 glyph names into each:
  1.7 MB per face, 50 faces. shell/backend/sharedfonts.cpp opens fonts instead: one mapping for all threads, no names,
  0.7 MB. tst_sharedfonts compares every glyph's outline with FreeType's own.
- **OpenGL contexts, 106.** Qt Wayland makes a second context per window for title bars Shelf doesn't have (1.5 MB each),
  and Mesa's helper threads came back for every panel opened after the first frame, because the variable that turns them
  off was removed too early. shell/backend/glcontexts.cpp refuses the first and turns off the others per context.
- Not worth more code: Dock icons kept in main memory (about 4), the cache of decoded icons (at most 16).

Speed, medians of 3 alternating runs: first opening of the 18 panels 738 -> 618 ms in total, later openings 120 -> 118;
CPU per animation frame 1.4-2.1 ms before and after, p95 frame time 17 ms at the harness's 60 Hz.

### 25 December: hours of use

Same harness, r484 (712c0e7) -> this work after its review of 26 December; one shell at a time, medians of 4 and 2 runs, the last
two rows one run each. The fourth row is what the owner's r484 showed live after 54 minutes (273.5 / 169.8):

| State | RSS | PSS | private dirty |
|---|---|---|---|
| fresh, nothing opened | 236 -> 226 | 133 -> 128 | 109 -> 98 |
| every panel opened once, all still kept | 384 -> 353 | 280 -> 237 | 252 -> 211 |
| ten minutes later | 291 -> 279 | 186 -> 172 | 160 -> 146 |
| apps running, six panels used | 274 -> 262 | 171 -> 156 | 147 -> 129 |
| the same 11 min later | 252 -> 242 | 151 -> 138 | 125 -> 111 |

`tools/dev/soak.sh <prefix> <out>` is a long day in half an hour: panels, windows, notifications, wallpapers, a monitor that comes
and goes, light and dark; one round has the turnover of ten minutes. It fails if the second half still grows. RSS / PSS, MB:

| After | 0 h | 2.7 h | 5.3 h | 8 h | 10.7 h | 13.3 h | 16 h |
|---|---|---|---|---|---|---|---|
| before | 233 / 129 | 334 / 224 | 348 / 241 | 385 / 276 | 438 / 329 | 452 / 345 | 487 / 379 |
| now | 229 / 123 | 375 / 255 | 367 / 248 | 375 / 253 | 389 / 269 | 380 / 261 | 382 / 263 |

Before, it grew by 101 MB in the second eight hours, now by 7. **Until about the eighth hour of such use it takes more than before**
(up to 40 MB), because panels that were opened several times stay. Open files 205 -> 352, p95 frame time 17 ms in both.
**With every panel in use all day RSS and PSS are over 250**; a desk with the everyday panels is under it.

- **The growth was the leak in Mesa** (zink on NVK, 26.3.1): every context destroyed while another one draws leaves 0.15-0.2 MB,
  and each panel that closed for good destroyed one. A hidden window costs 4 MB though (Apps, About and the widget gallery 11-12), so
  Shelf lets a kind of window go three times and then keeps it (shell/backend/surfacememory.h). Measured instead of three: always
  letting go +102 MB in eight hours; eight times 390 / 275 after 16 hours. [mesa-context-leak.md](mesa-context-leak.md) is the report
  for Mesa, not sent.
- **One set of font tables** for all faces of a file, not one per window (shell/backend/sharedfonts.cpp). Nine windows: 80 -> 48 MB heap.
- Portal, polkit and net agent trim after a window (shelfkit/src/heap.h): the portal after six Open dialogs 143 -> 50 MB private.

Taken out again in the review:

- **Handing pages of zeros back** (MADV_PAGEOUT): 5-8 MB of RSS. The scan ran at the lowest priority and held the allocator's and the
  address space's locks while it did: with every core busy, malloc or mmap on another thread waited up to 1.5 s for it.
- **glReleaseShaderCompiler**: no difference in RSS or PSS in three runs each.

Off switches, to find a culprit: SHELF_SHARED_FONTS=0, or SHELF_MEMORY_SAVERS=0 for all.

**At rest** (two displays, clock with a second hand and System widget in sight): shell 0.24 -> 0.13 % of a core, KWin 0.14 -> 0.11 %.
Wake-ups of the shell stay at 20-23 a second: the second hand every second, the widget every two, no D-Bus traffic. The System
widget draws only when a number it shows has changed, and not at all while windows cover it (shell/backend/seenarea.h).

**The session** (live r396, only read, 25 December): 625 MB PSS of 1434. Shell 146-152, Xwayland 28, Jarvis agent 24, kded6 17, portal 17, polkit
agent 16, portal-kde 18, PowerDevil 15, Baloo 13 + 3, net agent 12, ksecretd 10, startplasma 9, activity manager 8.

| Process | Why it runs | Could go |
|---|---|---|
| shelf-agent | Jarvis; starts with the session, D-Bus name org.shelf.Agent1 | 2 MB less without PyGObject (done). On demand: the first answer would wait for Python to start |
| xdg-desktop-portal-shelf | file dialogs; started by D-Bus on first use | no |
| shelf-polkit-agent, shelf-net-agent | have to be registered before somebody asks | no |
| kded6 | status icons (StatusNotifier watcher) | no |
| PowerDevil | screen dimming, sleep, brightness | no. Wakes 12 times a second by itself (its display_recheck thread) |
| portal-kde | screen sharing, printing, global shortcuts | no |
| ksecretd | saved passwords | no |
| Baloo | file search in Spotlight and Finder | no |
| gmenudbusmenuproxy, xembedsniproxy, kactivitymanagerd | nothing in Shelf's code names them: GTK 2/3 menus, old tray icons, Plasma's activities | 5 + 4 + 8 MB, the owner's decision; what other programs lose was not tried |

**Vulkan instead of OpenGL** (`QSG_RHI_BACKEND=vulkan`, no code needed) would take another 65-75 MB off: 206 RSS in the
second row, 190 in the third. Not switched on: every opening takes 10-15 ms longer and the first one of a panel twice as
long, and it was only tried in the nested session.

RSS counts shared pages in full: about 130 of the 243 fresh are library code and fonts that KWin and the other Qt apps have
in memory anyway. Proposal, the owner decides: keep 250 MB, as **PSS**, after use.

## First launch, empty, error and offline states

`tools/dev/app-states.py` starts every app in these states in a nested session with a throwaway home, light and dark,
and takes a picture of each. Fixed with it: Preview without a document and its alerts, Quick Look for files it can't
read, the App Store without a catalog, Finder's reasons for a folder it can't show (also in column and gallery view),
Settings' sidebar (no results, selected row out of view), About and Jarvis headers, the terminal greeting's white text in
Light, and the disabled zoom button in Light. Preview asks for a PDF's password since the apps round.

## Keyboard and screen reader

Every Shelf app and panel can be used without a pointer, and its controls have names and roles. `tools/dev/a11y-audit.py` goes
through all of them with Tab and reads them as a screen reader does (AT-SPI on the nested session's own bus).

- Qt Quick: ShelfKit's `KeyboardAccess` does it for every control that takes a click, so new ones need nothing. Tab and
  Shift+Tab, Space; a list is one stop, with the arrows inside; Escape and Return stay with the dialog. A symbol without
  words gets its name from a table there; `accessibleName` overrides it, `keyboardSkip: true` leaves something out.
- Qt Widgets (Preview, TextEdit, Terminal, Activity Monitor, Archive Utility): `apps/common/widgets/widgetaccess.h`. Where Tab
  is typed into the document, Ctrl+F5 goes to the toolbar and Escape back.
- Left: tried with AT-SPI queries, not with Orca speaking. The rows of a pop-up menu are announced as the highlight moves, but Qt
  leaves pop-up windows out of the tree, so a reader can't browse them.

## A working day

`tools/dev/day-e2e.py` works through a day with real pointer and keys on two displays: a zip unpacked, files renamed and sorted, a
text edited and saved as a PDF, a PDF signed, a screenshot drawn on, all of it found in Spotlight and looked at with Quick Look, moved
about with five Undos and five Redos (compared byte by byte), two Spaces. Found and fixed with it:

- A document saved in TextEdit or Preview vanished from Spotlight: Baloo took the atomic swap for a deletion (safesave.cpp).
- Spotlight never looked inside files.
- Finder went on showing a folder that had been deleted, renamed or undone; now it goes to the nearest one that is left.
- Quick Look of one file: the arrows did nothing; now they go through the folder and the selection follows.
- Finder's and the Open/Save panels' menus only worked with the pointer.
- QML errors in the log each time a Save panel closed.

`tools/dev/scale-walk.py` opens the apps at 100, 125 and 150 % and turns them between light and dark while open. Fixed with it: seams
between Terminal's block characters where a cell doesn't end on a whole pixel (Konsole's smoothed edges; its lines are drawn to the
pixel there, text stays smooth), TextEdit's page staying dark after a change to Light, TextEdit white on a dark desktop when started
without the KDE platform theme, and Archive Utility taking a zip cut off between two files for a whole one.
