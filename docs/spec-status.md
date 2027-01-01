# Spec status: IDEA2.0.md against the code

Audit of every testable requirement in [IDEA2.0.md](IDEA2.0.md), in its order, on commit 3ec5fcc (27 December 2026).

| Status | Means |
|---|---|
| **done** | built, and the evidence was looked at for this audit |
| **partial** | works, but part of the requirement or of its proof is open; the last column says which |
| **missing** | not built |
| **in progress** | being built on the branch named; that branch's own test logs were read, merged here since, if the row says done |
| **owner** | needs his hardware, account, decision or sudo |
| **dropped** | given up by the spec itself, or put off by it until after 1.0 |

180 rows done, 40 partial, 7 missing, 0 in progress, 24 owner, 6 dropped.

† = run for this audit on 3ec5fcc: CTest (117 in the sandbox and finder-core), the tools tests (248), the token check, and the nested drivers so marked. Everything
else in the evidence column was read (code, test, capture or older log), not run again. Numbers in brackets like [K3] point to "Contradictions".
‡ = built and run in a second round the same day, on gg-typing; the rows with jarvis-cards-e2e.py on 28 December, on gg-controls; those with calendar-e2e.py, settings-rows.py and sound-timing.py on 29 December.
Everything nested runs in a private KWin; "not tried live" means exactly that.

## 0 and 10: milestone gates

| Gate | Status | Evidence | Open |
|---|---|---|---|
| M0 nouveau+NVK at the native rate, GSP, repo, CI, tokens, importer, empty session, fallback session | partial | nouveau with GSP 570.144 (kernel log), no NVIDIA package, no old EDID parameter on the kernel line; `/usr/share/wayland-sessions` has shelf and plasma; tokens and importer † | KWin in legacy mode-setting (8.3); CI never run (owner). Hyprland is gone, Plasma is the fallback |
| M1 a full working day with third-party apps | owner | day-e2e.py † is a working day of Shelf's own apps | his day; `shelf-keyd-appd` is off on his PC, see 5.10 |
| M2 side-by-side eye test | owner | compare.py, run-compare.sh | his eyes; dark stills (12.6) |
| M3 all gestures 1:1 | owner | gestures injected into KWin (tools/dev/gesture.py) | a touchpad |
| M4 no KDE UI from any Shelf surface | partial | [m4-no-kde-ui.md](m4-no-kde-ui.md), tools/tests/test_no_kde_ui.py † | the KWallet prompt (owner: kwallet-pam) |
| M5 Jarvis does 20 scripted tasks with correct confirmations | done (mock) | agent/tests/test_tasks.py †: each consequential tool allowed and refused at least once, and the suite fails without the gate | the real model (owner) |
| M6 14 days without a crash | owner | `shelf-record`, 27 December: 6 of 14 days, last crash 16 December | the days. It also lists five days on which the PC "went off without shutting down" (16, 17, 23, 24, 26 December) |

## 1 Goals

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Indistinguishable at a glance, light and dark | partial | see 12 | dark material, the blind test |
| Apple's names and layout | partial | menus, panes and apps carry them | "About This Computer" instead of "About This Mac" (shell/menubar/Menus.js), Jarvis for Siri |
| macOS muscle memory (Cmd, gestures, Cmd+Space, Tab, Q, Shift+4) | partial | menukeys †, shellkeys † | per-app keys are off on his PC (5.10) |
| Native refresh on the open NVIDIA stack | done | DP-1 at 239.76 Hz; budgets below | the spec still names the old 200 Hz screen [K15] |
| Survives `pacman -Syu`; Plasma beside it; `shelf-update --rollback` | partial | tools/tests/test_shelf_update.py, test_rollback_doc.py † with fakes | rollback never used on the real PC (owner) |
| Daily-use bar: Wi-Fi, Bluetooth, audio, hotplug, sleep, lock, notifications, screenshots, installs, Flatpak | partial | each has its row below | sleep has never worked on this PC (11), Bluetooth is off, repository apps install through PackageKit (6.7) but that package isn't on his PC yet |

## 2 Design target

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Glass: four layers, less see-through | done | kwin/effects/glass (blur, tint, lens, rim, noise shaders); glass-corners.py †, desktop-shading.py † | values are the measured ones, not 4.3's [K2] |
| Liquid Glass slider drives every surface live | done | shell/Main.qml, AppearancePane.qml; tst_settings † | |
| One window radius, compositor clips all | done | glass.cpp clips undecorated windows too, radius 15 measured | spec says 12 [K2] |
| Active and inactive shadows | done | measured, SPEC-window-chrome.md 6; within 0.4 % | |
| Unified toolbar; shared sidebar with coloured icons | partial | each app has its own Toolbar.qml and Sidebar.qml to the same measures | "one component" isn't met; users don't see it |
| Menus text-only but for an allowlist | done | shell/menubar/Menus.js, light-menu_apple.png †; the reference shows the same three icons | |
| Search or Ask; Apps view | done | 5.4, 5.7 | |
| Wallpaper animates on unlock | done | unlock-anim.sh † | not seen after a real password |
| Wallpaper screen saver | done | tools/dev/saver.py: `RESULT ok`, 200 starts and stops | |
| Typing on the lock and login screens | done | docs/lock-screen-typing.md; tools/dev/saver.sh (typed, silent, masked, retry, endkey, wake, replug, counted), tools/dev/login-typing.py | the login screen wants a second Return for a password sent during a check |
| HDR highlights (stretch) | owner | | atomic mode-setting and an HDR display |
| Reference pack before M2 | partial | 156 stills of 27, INDEX.md | 12.7 |

## 3 Architecture

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Components as built; plasmashell, KRunner, ksplash and KDE's OSD kept out by drop-ins | done | session/systemd; tools/tests/test_session_defaults.py † | |
| ShelfKit `KeyboardAccess` for every clickable control | done | a11y-audit.py † | the control set is only partly shared: Settings, Finder and the portal have their own buttons and pop-ups |
| startshelf, shelf.desktop, shell and agent services, clean-up | done | session/startshelf; login-session.py cases (16 of 16, 26 December) | |
| A broken build never locks him out | done | start-stress.py, `shelf-shell-again.service`, Plasma session installed | |
| CI rebuilds on every Plasma point release | owner | .github/workflows/ci.yml; the weekly run is commented out | Actions minutes |

## 4.1 Asset pack

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| shelf-assets import, convert, check; SHA-256 manifest; stand-ins | done | tools/tests/test_tools.py † | |
| Fonts, cursors, symbols, icons, wallpapers, sounds | done | icon-audit.py †: 711 of 712 fine, the other is a hidden LibreOffice entry; the captures † show SF Pro and Apple's icons | |
| Apple folders and stills untracked in git; CI fails if a file comes back | missing | `git ls-files`: 1661 files under apple-assets/ and 280 pictures under design/. tools/check-assets.sh allows them on purpose, .gitignore says so | large, and the builds of shelf-icons and shelfkit read them from the checkout. History keeps them: his decision [K1] |

## 4.2 Typography

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| SF Pro everywhere, Text below 20, Display from 20; SF Mono in Terminal | done | tokens `typography`, tools/gen-tokens.py; captures † | |
| Rendering settings | done | `FREETYPE_PROPERTIES` in session/startshelf, fontconfig from shelf-assets | |
| Roles and sizes | done | tokens `typography.roles`, measured on the stills | |

## 4.3 Tokens, glass, shape, motion, third-party apps

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| tokens.json is the only source; QML, KWin, GTK, Kvantum, colour schemes come from it | done | gen-tokens.py `--check` †, test_motion.py † | |
| 8 accents, Multicolour, This Mac | done | AppearancePane.qml, tst_settings `accentThisMac` † | |
| Colours, radii, shadows, motion as listed | done | measured values replace the spec's starting points, as section 2 asks | [K2], [K3] |
| Reduce Transparency, Reduce Motion | done | reduce-motion.py; Accessibility panes | |
| GTK 3 theme, libadwaita colours, Kvantum | done, off by default | tools/shelf-app-theme, tools/tests/test_app_theme.py † (undo restores every byte) | libadwaita: no such app installed |
| Flatpak overrides | partial | set and undone by the same switch | not tried with his Flatpaks |
| Shelf's traffic lights on Electron and other apps | partial | shelf-decoration for whoever lets KWin draw the title bar (Electron with its normal frame too). With "Use Shelf's colors in other apps" on: GTK 3 header bars (apps-menus-e2e.py `gtk`), GTK 4 and libadwaita 1.10 (foreign-look.py in light and dark: round, at the left, 23 px apart); the shell answers GTK 4's question for the side (backend/portalsettings.h, tst_portalsettings) | Electron apps that draw their own bar (VS Code, Slack) keep grey buttons, at the left with the setting on. VS Code gets the lights with its own `window.titleBarStyle: native`, his decision. A plain GTK 4 bar without libadwaita stays light in Dark Mode |

## 5.1 Menu bar

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Full width on every display, "Show menu bar background" | done | two-screens.py †; MenuBarPane.qml | 28 px tall, not 24 [K4] |
| Apple menu | done | light-menu_apple.png †, menus.test.mjs † | |
| App menu: About, Settings, Services, Hide, Hide Others, Show All, Quit | done | menu-keys.py †, tst_appinfo † | Services: other apps can't add their own |
| Exported menus (DBusMenu; Shelf, Qt, GTK 3) | done | tst_appmenu †, tst_finder `menuExport` † | GTK 3: see the note under this table |
| Finder's menus while the desktop is in front | done | apps-menus-e2e.py `desktop`, menus.test.mjs † | no Clean Up By and Show View Options: the desktop has neither |
| Fallback menus, best effort | done | fallback-menus.sh †, 16 of 16 items; Flatpak Electron apps with stand-ins in a sandbox: apps-menus-e2e.py `electron`, tst_appmenu `menuKindOfFlatpaks` | not tried with his own VS Code and Slack |
| Help searches all menu items | done | MenuPanel.qml; menus.test.mjs † | exported menus only |
| Clock and its options | done | clock-format.test.mjs †, tst_minuteclock † | |
| Order on the right | done | BarOrder.js | [K4] |
| Status items as templates | done | tst_statusitems † | |
| Cmd+drag reorders | done | menubar-order.test.mjs †, menubar-drag.py † | not tried live |
| Items without room | done | hidden without a sign, chevron off by default: menubar-items.py † with 0 and 25 extras | 5.1 still asks for the chevron [K4] |
| Over full-screen apps | done | fullscreen-bar.py † | opens after 100 ms at the edge, the spec says 300; Apple's time isn't measured |
| Automatically hide the menu bar on the desktop | done | menubar-hide.py, fullscreen-stays.py, full-screen-rule | macOS's four choices, default "In Full Screen Only". With "Never" and "On Desktop Only" full-screen windows begin under the bar; games and apps that insist get the whole display. Not tried: a real game, a browser's video, two real monitors |
| Ctrl+F2 and Ctrl+F3 | done | menu-keys.py †, a11y-audit.py † | |

GTK 3, tried for this audit with a small test program: its menus appear in the menu bar, and with a normal title bar it gets Shelf's traffic
lights. With a header bar of its own it has one cross on the right, unless Shelf's colors in other apps are on.

## 5.2 Dock

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Position, size, sections, 3 recents, Downloads, minimized windows, Trash | done | tst_docklayout †, tst_folderstack †, captures † | icons 56 and radius 20 as measured [K2] |
| Running dot, bounce, attention | done | SPEC-desktop-motion.md 7 | goes on for at most 6 s, not 3 |
| Magnification with clicks passing through | done | motion-check.py: curve as measured | |
| 200 fps magnification without dropped frames | partial | p95 on time at 240 Hz | 0.6 to 0.7 % late frames |
| Click launches or raises all windows; Genie or Scale | done | genie-stress.py †; DesktopDockPane.qml | |
| Right-click menu, Option for Force Quit | done | menu-keys.py † | |
| Reorder, drag out ("Remove", puff) | done | shell/dock/Dock.qml | read only: no driver drags an icon off the Dock |
| Drop a file on an app or on the Trash | done | day-e2e.py †, tst_apps `filesOnADockTile` † | drop on an app: only its command line is tested |
| Badges and progress | done | tst_statusitems † with a stand-in | not seen with a real browser download. Settings > Notifications > app > "Badge application icon" switches it off: settings-rows.py ‡ |
| Auto-hide, Opt+Cmd+D | done | tst_settings `dockModes` † | |

## 5.3 Windows and switching

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Traffic lights, title band, corners, shadows from the same tokens | done | decoration/, unsaved-dot.py † | 14 px, 23 px apart, band 32 as measured [K2] |
| Green button: full screen, Option zooms, hover shows the tile menu | done | tile-menu.py †, window-motion-stress.py | "Move to display" not tried with two |
| Double-click the title: zoom or minimize | done | kwinrc, DesktopDockPane.qml | |
| Cmd+Tab with Q, H, Down; Cmd+` | done | shell-keys-e2e.py † | |
| Hide, Hide Others | done | shell/backend/windows.cpp, menu-keys.py † | |
| Drag to an edge with a glass preview; Ctrl+Opt+arrows | done | tile-preview.py † | quarters by dragging to a corner: KWin's own, not checked |
| ShelfKit, Qt, GTK 4, Firefox and VS Code all with lights, corners, shadow | partial | ShelfKit, Qt and Zen looked at; GTK 4, libadwaita, Electron and VS Code: foreign-look.py, corners and Shelf's shadow (glass/csdshadow.cpp; the rounding had cut the apps' own away) | lights: row "traffic lights on Electron" in 4.3; Firefox (looked at in the USB image) has corners but its own flat buttons: one cross on the right, or all three on the left with Shelf's colors in other apps on |

## 5.4 Spotlight

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Pill, expanding results | done | light-spotlight_lock.png †, SPEC-spotlight-apps.md | sizes from the stills, centred by his wish [K5] |
| Applications, System Settings, files, folders, calculator, conversions, definition, web, actions, clipboard | done | calculator, conversions and spotlight-actions tests †, tst_dictionary †, tst_filesearch †, "define ocean" † | WordNet lacks some everyday words |
| Ask: question, Tab or mic | done (mock) | Spotlight.qml; jarvis-picture-e2e.py † | the mic needs whisper.cpp |
| Keys: arrows, Enter, Cmd+Enter, Cmd+C, Cmd+Up/Down, Esc; preview | done | shell-keys-e2e.py †, apps-round-e2e.py † | |
| Ranking by use | done | tst_apps `ranking` †, `usageNeverBeatsABetterMatch` † | recent apps, not SQLite |
| Visible within 80 ms, results within 50 ms a key, selection stays | done | 12 ms (24 December); the definition is read from a mapped file | files come after 120 ms of rest on purpose |

## 5.5 Control Center

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Golden Gate's grid of floating tiles | done | light-cc.png † beside 27-Golden-Gate-Finder-Control-Center.png | not a 320 px popover [K6] |
| Every tile acts; modules open in place; Edit Controls | done | cc-tiles.py †, tst_cclayout `noDeadControl` † | |
| Keyboard Brightness tile | done, untested on a keyboard | only with a `*kbd_backlight*` LED in /sys, then below the default tiles and in Edit Controls; a click opens the slider, logind sets it without a password: tools/dev/keylight-tile.py in light and dark with a made-up LED and a stand-in for logind, tst_hardware `keyLights`, tst_cclayout `onlyWithTheHardware` | no keyboard with a light here; Settings > Keyboard has no slider for it; no HUD for the keyboard's own key |
| Join a WPA2 network, pair headphones, switch output | partial | tst_netmock † against stand-ins | nothing was paired for real; pairing a new device starts in Settings |
| Display brightness, external screens | done | shell/backend/brightness.h, tst_brightness † (KWin's DDC) | |
| Now Playing | done | tst_nowplaying †, music-zen.sh | |

## 5.6 Notifications and widgets

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Server, banners, actions, inline reply, per-app style, stacks | done | tst_notifications †, dark-nc.png † | |
| Swipe a banner away | done | banner-swipe.py † | not on a real touchpad |
| Panel by the clock | done | captures † | |
| Panel by two fingers from the right edge | missing | see the note under 12.3 | can't be done cleanly in KWin |
| Widgets: Calendar, Weather, Batteries, World Clock, Now Playing, on the desktop too; Edit Widgets | done | tst_widgets †, tst_weather †, tst_worldclock †; the Calendar shows what is next in Jarvis' local calendar (macOS' Up Next), a click opens it in Jarvis: tst_calendarevents ‡, calendar-e2e.py ‡ in light and dark | the look with events is an estimate, no still of 27 shows it |
| To-do widget; Focus filters and allowed people | dropped (1.1) | 12.6 | [K11] |
| Focus: Do Not Disturb, own modes, schedules, allowed apps | done | tst_settings `focusModes` †, tst_notifications `focusAllowedApps` † | |

## 5.7 Apps

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Opens from the Dock and by pinching, search focused | done | captures †; shellgestures.cpp | F4 is left to apps on purpose; the Launchpad key works |
| Categories, recents row, search | done | light-apps.png † beside 27-Golden-Gate-Apps.png | |
| View switches (name or category, icons or list) | done | the "…" has Grid and List: apps-menus-e2e.py `appsview` | Apple's text names Grid, List and iPhone apps, which Shelf has none of; the list's look is an estimate [K7] |
| Programs that came along with Shelf stay out | done | Konsole, Kvantum Manager, Qt's tools: AppsModel::cameWithShelf, tst_apps `programsThatCameWithShelf` | reads pacman's log; without it they show |
| Right-click: Open, Keep in Dock, Show in Finder | done | AppsView.qml | |
| Move to Trash (uninstall) | done | tst_appremover †; Flatpaks through flatpak, packages through PackageKit with the password sheet | not yet used on his PC |

## 5.8 Mission Control and Spaces

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| F3, Ctrl+Up, swipe, hot corner; Spaces bar, "+", drag between Spaces | done | kwin/effects/missioncontrol; day-e2e.py † (two Spaces), two-screens.py † | |
| App Exposé, Ctrl+Left/Right, 1:1 | done | motion-check.py; gesture.py | touchpad (owner) |
| Full screen is a Space of its own | done | window-motion-stress.py | |
| Displays have separate Spaces | done | session/xdg/kwinrc; two-screens.py † | |

## 5.9 Boot, login and lock

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Plymouth, SDDM and lock screen themes | done | CTest lock-screen-unlock-flow † and login tests †; both are what his PC uses | |
| Caps Lock, user switcher, Sleep, Restart, Shut Down | done | themes/login/LoginScreen.qml | |
| Now Playing and notifications on the lock screen | done | tst_lockfeed †, lock-feed.py | not with a real lock |
| Unlock animation, 400 ms | done | unlock-anim.sh † | |
| Fingerprint | owner | LockScreen.qml takes it | no reader, fprintd not installed |

## 5.10 Keyboard

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Alt is Cmd, Super is Option; Mac-layout variant | done | keyd/base.conf, mac-layout.conf, CTest keyd-* †; his /etc/keyd/shelf.conf is the same file | |
| Text navigation by Cmd and Opt | done | keyd/base.conf, typing-e2e.py † | |
| Terminals, browsers, games, Emacs keys: per app | owner | keyd/apps.conf, tst_keydapps † with a fake keyd | **`shelf-keyd-appd.service` is disabled on his PC**, so none of this happens there: Cmd+C in other terminals is SIGINT, Ctrl+A in Shelf's fields is Select All. `sudo systemctl enable --now shelf-keyd-appd`, then try |

## 5.11 Trackpad and mouse

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Natural scrolling, tap to click, two-finger right click, flat acceleration by default | partial, untested on a touchpad | `shelf-firstrun` writes KWin's defaults for touchpads at a new account's first login (`[Libinput][Defaults][Touchpad]` in kcminputrc, read in KWin 6.8.4's source), test_session_defaults `test_a_macs_touchpad_for_new_accounts_only`. Accounts where Shelf or Plasma ran, or with device settings, stay as they are; mice never read it | needs a real touchpad. Acceleration is libinput's own; natural scrolling for a mouse stays off, his decision |
| Three and four finger gestures | done | shellgestures.h, desktopreveal.cpp, main.qml of Mission Control | touchpad (owner) |
| Two fingers sideways: back and forward | done, untested on a touchpad | ShelfKit SwipePages.qml in Finder, Settings and App Store: the page goes with the fingers 1:1 and turns from 30 % of its width or with a flick; strips, wide lists, up and down and wheels keep what they do. shelfkit-swipe; tools/dev/swipe-back.py in light and dark with KWin's own touchpad scrolling | distances and speed are estimates; behind the leaving page is an arrow, the other page comes when the fingers let go (a Mac's Safari shows it at once). App Store got Forward (Cmd+]) |
| Two fingers from the right edge | missing | note under 12.3 | |

## 5.12 Screenshots

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Cmd+Shift+3, 4, 5, Space for a window, names, sound | done | screenshot-e2e.py †, tst_screenshots † | the first of two runs failed at load 28: the toolbar was slow to close, once over 5 s; cause not looked for |
| Thumbnail: Markup, drag, swipe | done | textedit-e2e.py † | not dropped on a third-party app |
| Recording | partial | apps/screenshot/src/recorder.cpp, tools/dev/recording-sound.py (made-up devices, private sound server) | Computer Audio, Microphone, both and neither: the right tones and only those are in the file, as long as the picture within 0.3 s, in 11 of 12 recordings. Once (Computer Audio, drawn in software on a busy PC) the encoder stalled: the last 3 s of the picture were lost and 8 s of silence added before the watchdog saved the file. Cause unknown, not seen again in 8 more. Never with a real microphone or a hardware encoder |

## 5.13 Desktop and HUDs

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Files on the desktop, drag with Finder | done | tst_desktopfiles †, desktop-layout.test.mjs † | |
| Use Stacks; Quick Note corner | dropped (1.1) | greyed out in the desktop's menu | [K11] |
| Wallpapers, light, dark, time of day | done | WallpaperPane.qml | |
| Hot corners, HUD with tick | done | tst_settings `hotCorners` †, dark-hud.png † | |

## 6 Apps

| App | Status | Evidence | Open |
|---|---|---|---|
| **6.1 Finder**: four views, tabs, tags, path and status bar, Get Info, Go to Folder, rename, Trash, spring-loading, Applications | done | tst_finder †, apps-round-e2e.py †, day-e2e.py † | seven tag colours only |
| 10,000 files | partial | tst_finder `bigFolder` †, finder-columns.py (COLUMNS_ONLY=big: processor time of each frame without the drawing) | Work of a frame in Column view with 10,000 files: wheel 2.0 ms (95 %: 4.0), arrow key held 1.6 ms (was 10.4), scroll bar 2.4 ms (95 %: 4.1), in frames that carry two to three times the rows of one at 240 Hz. Drawn in software, never measured on the graphics card. A folder's first picture still takes up to 25 ms |
| Connect to Server | owner | ConnectServer.qml | a real server |
| **6.2 System Settings**: layout, search, links | done | captures †, tools/tests/test_settings_index.py †, spotlight-actions.test.mjs † | |
| Panes | partial | all of the list exist; Settings' controls clicked one by one by click-round.sh | 25 rows are greyed out, each with its reason: "Settings rows that are greyed out" below. Seven that were grey work since 29 December: settings-rows.py ‡, light and dark. Input sources, VPN, text highlight, folder colour and Ctrl-scroll zoom work since the second round (settings-round.py ‡, settings-vpn ‡). VPN only against a stand-in for NetworkManager; OpenVPN files need networkmanager-openvpn. In Displays, High Dynamic Range and variable refresh rate appear for a display that can do it (displays-hdr.py against a stand-in; no such display here). Startup Disk and automatic login only show |
| Password sheet over polkit; users | done (stand-ins) | users-e2e.sh † | a real account (owner) |
| **6.3 Quick Look** | done | tst_quicklook †, panel-quicklook-e2e.py †, quicklook-office-e2e.py † | charts and pictures in Office files, old .doc/.xls/.ppt [K12] |
| **6.4 Preview**: zoom, rotate, crop, size, export, markup, signature, order and delete pages, forms | done | six CTest suites †, preview-e2e.py †, signature-e2e.py † | |
| Insert pages from another file | done | preview-insert.py ‡, preview-pdf-test, preview-pagemix-test, preview-pdfwindow-test ‡; pages dragged from one window into another are copied: preview-pages.py, preview-pdfwindow-test `pagesFromAnotherWindow` | Markup on a copied page becomes part of it; cropped pages can't go; no key turns the copy into a move |
| Printing | owner | print sheet † | a real printer |
| **6.5 Open and Save panels** | done | tst_portal †, panel-quicklook-e2e.py †; the pickers of Settings (account picture, VPN file) and the Setup Assistant get them too: file-panels.py, light and dark | |
| Terminal: opacity and blur of the background, per profile | done | terminal-profiles-splits, see-through.py terminal † (without a graphics card) | 100 % by default; tab bar and title bar stay opaque |
| **6.6 Terminal**: profiles, tabs, panes | done | terminal-profiles-splits †, terminal-e2e.py † | Cmd+D goes to KWin's Peek at Desktop until he moves that key; `shelf-firstrun` prints it |
| **6.7 Activity Monitor**: looks like macOS 27's (SPEC-activity-monitor.md), columns to choose, menus, inspector, Sample Process, CPU Usage, CPU and GPU History, Dock icon and the Dock tile's menu | done | proc fixtures and ui tests † (`sampleSaysWhatAProcessDoes`, `sampleOfABusyProcess`, `dockMenu`), shell-statusitems `menuOfTheApp`, tools/dev/activity-e2e.py † (part sample) | No source on Linux: energy per process, idle wake-ups, network per process. Nothing per process from nouveau for the GPU. It says so. Sample shows call stacks only where kernel.yama.ptrace_scope is 0, which Arch doesn't have; else it says why. No Spindump, no System Diagnostics: Apple's own reports |
| **6.7 App Store**: Flathub | done | three CTest suites † | the real Flathub isn't part of a test |
| App Store: Arch packages | done | [packagekit.md](packagekit.md): tst_appstore_packagekit †, store-e2e.sh ‡ against the real PackageKit in a sandbox, appstore-arch.py ‡ | not yet used on his PC; a new KWin or Qt version goes through shelf-update |
| App Store: AUR | done, untested for real | [aur.md](aur.md): tst_appstore_aur, appstore-aur.py | build files read and agreed to first, built as the user in a sandbox; no package of the real AUR tried yet |
| TextEdit | done | three CTest suites † (`tablesSurvive`, `tableIsEditedAndSaved`, `listsSurvive`, `listsFromWord`, `tabStopsAndFaces`, `tablesFromTheMenu`), typing-e2e.py †, tools/dev/textedit-tables.py | Typeface pop-up, list pop-up, ruler (indents, tab stops), Format > Table. A table inside a table, a list with odd numbering and overrides can't be kept: the file is then never saved over without asking. Borders are drawn one by one; row heights, shading patterns and hyphen bullets (shown as a dot) are only kept in the file. Never opened in Word or on a Mac |
| Calculator: Basic, Scientific, Programmer, Convert | done | three engines against oracles † | Math Notes: 1.1 |
| Archive Utility | done | archive-core †, archive-e2e.py † | locked 7z and rar need 7zip |
| Disk Utility, Font Book, Console, System Information | dropped (later) | | |

## 6.8 Music

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| YouTube Music in its own Zen profile, Better Lyrics, Now Playing, media keys, Dock menu | done | test_shelf_music.py †, tst_nowplaying †; music-real.sh ok on 26 December | |
| Window layout, player, lyrics, Up Next, full-screen player, no YouTube names | done | tools/dev/music-page.py and tools/dev/music-strip.py (nothing beside or on the capsule, 1400 to 720 px): `RESULT ok` | only tried signed out; the player sits at the bottom, as in the picture [K8]; frame times only nested, late at 240 Hz ([music.md](music.md), "What it costs") |
| MiniPlayer, nine menus, shortcuts, closing to a dot, song banner | done | tools/dev/music-app.py logs, with and without a lock: `RESULT ok`; a covered window rests | not on two displays or with keyd |
| No Lossless, Atmos or Sing badges | done | nothing in session/music names them | |
| Passes the still test, light and dark | owner | | a dark picture of Music isn't in the pack |

## 6.9 Mac apps

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Unmodified Mac apps through Reef | partial | spike of 30 Dec in a virtual machine (results in IDEA2.0.md 6.9): four Mac apps run on Arch in a Shelf session; nothing of it is in Shelf | own menus, resizing by the edges, shadows, quitting, Dock icon, status item position; a real graphics card; packaging. After 1.0, and his decision |

## 7 Jarvis

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Daemon, streaming, plan or key, cap, cache, fast path | done (mock) | agent/tests †, agent-dbus-e2e † | the real model (owner) |
| Speech to text, spoken answers | owner | voice.py, tests with stand-ins † | whisper.cpp, piper and models aren't installed |
| Opt+Space, menu bar button, Spotlight mic | done | shellstate.cpp, VoicePill.qml | |
| Wake word | owner | [wake-word.md](wake-word.md) | his decision; not built |
| First word within 1.5 s and 300 ms | partial | own share 2.5 ms, fast path 2.7 ms | with the real model and voice |
| Pill growing into the answer card, follow-ups | done | SPEC-center-panel-motion.md, center-motion.py | |
| Glowing edge round the screen | missing | | not on any reference of 27 [K9] |
| Rich cards (weather, calendar, files, switches) | partial | Jarvis app and Spotlight's answer card, one implementation (JarvisCard.qml): weather, windows, reminders, calendar events, notes, files, a switch for Dark Mode, Wi-Fi and Bluetooth; rows and switches take the mouse and the keyboard: test_everyday_tools.py, test_notes.py, jarvis-app-flow, shell-writesource †, jarvis-cards-e2e.py ‡ | Sizes are estimates, no still of 27 shows one in the Siri app |
| "+" to attach a file or screenshot | done | Composer.qml: the file panel, or an area of the screen while the window waits in the Dock; jarvis-app-flow, shell-screenshots †, jarvis-cards-e2e.py ‡ | no mic beside the field |
| Jarvis app: history, search, pinned | done | jarvis-app-flow † | the still has a one-line summary under each title and a picture |
| Ask Jarvis on text and pictures; Write with Jarvis | done (mock) | jarvis-picture-e2e.py †, tst_writesource †, textedit-e2e.py ‡; the right-click menu of every text field, one-line ones too, never of a password: field-menu.py, shelfkit-typing `menuOfAField`; from there a click on Replace puts the result in the selection's place, one step for Undo, never when the field's text has changed or the field is gone, and Return only copies: write-replace.py ‡, shelfkit-typing `replaceInPlace`, `replaceOverTheBus`, textedit-typing `writeWithJarvis`, shell-writesource `replace` ‡ | the QML fields' menu is the field's that has the keyboard; Replace is only there from that menu in Shelf's apps, not from the Edit menu, Opt+Cmd+J, Spotlight or other people's apps |
| Tools, read tier | done (mock) | agent/shelf_agent/tools.py; open windows, the Weather widget's forecast, reminders, a local calendar (events.py), notes (notes.py): test_everyday_tools.py, test_notes.py, shell-weather †, jarvis-cards-e2e.py ‡ | the calendar is Jarvis' own, no online accounts; calendar files (.ics) can be added, see the next row |
| Tools, reversible tier | done (mock) | open, volume, brightness, Dark Mode, Wi-Fi, Bluetooth, screenshot, timer, arranging a window (Undo puts all back), reminders with a notification at their time, events, also repeating ones (every day, every week on chosen days, every month or year, until a date; the notice, the card and the confirmation name the rule: test_calendar.py `RepeatToolTest` ‡), with an alert before them (missed while off: told once at the start; refused: tried again; a click opens the event in Jarvis, also after the daemon was restarted, and one that is gone says so; shell-notifications `whatAClickOpensInJarvis`), notes (text files in Documents/Notes, never replaced); after outside content they ask: an .ics file opened in Finder is shown first and added after a click, with repeating events (day, week, month, year; other rules: the first date only, and it says so), the same file twice adds nothing twice, Undo (button or Cmd+Z) on the page that says so takes back exactly what the file added or changed and names what was changed since and stays, damaged or huge ones are refused: test_ics.py ‡. test_everyday_tools.py, test_calendar.py ‡, test_notes.py, test_tasks.py †, jarvis-cards-e2e.py ‡, calendar-e2e.py ‡ | reminders are listed only in Jarvis, so a click on one just brings Jarvis forward; the Undo of an import is over once its page is closed or Jarvis is restarted; Jarvis' own repeating events know no other rules (every second week, the last Friday), he says so |
| Tools, consequential tier | partial | shell, write, move, delete, close a window, delete a reminder, an event or a note (to the Trash), MCP, each with a sheet: test_tasks.py † | nothing that needs root: "run as the user" only, no polkit |
| Screen awareness, off by default | done (mock) | test_screen.py † | |
| MCP, tiers, injected text is data | done | test_features.py, test_core.py † | |
| Computer use | dropped (1.1) | | |
| Settings pane, memory, history, retention | done | settings-jarvis † | usage is one bar and a count, no chart over time |

## 8 GPU

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Switch, verify, rollback | done | tools/gpu, [rollback.md](rollback.md) 9, test_rollback_doc.py †; his PC runs it | |
| Glass Full, Reduced, Off, chosen by itself or in Settings > Displays | done | glass.cpp `Quality=auto`; tst_glassquality.cpp ‡, tst_settingsbackends.cpp ‡; nested: flat when the processor draws | the measurement at the first login has not run on a real card |
| 1.5 ms of glass; magnification and Mission Control at full rate | partial | "Performance budgets" below | Mission Control misses at 240 Hz |
| nouveau.atomic=1 as a second boot entry | owner | tools/vm/test-bootentry.sh | needed for VRR, HDR and planes |
| Report the Mesa leak | owner | [mesa-context-leak.md](mesa-context-leak.md) | his account sends it |

## 9 Repo, packaging, install

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Layout, packages, meta package | done | one split PKGBUILD that fails on an unpackaged file | names differ from 9.1 and 9.2 [K13] |
| Hook warns, `shelf-update` rebuilds on a new KWin | done | shelf-kwin-rebuild.hook, test_shelf_update.py † | |
| install.sh, shelf-uninstall | partial | test_install.py ‡ with fakes: Arch and CachyOS, every kind of graphics card, other desktops, login screens and boot loaders, failures on the way, and back again | a real fresh machine; [hardware.md](hardware.md) |
| First run writes settings | dropped | reports only, the Setup Assistant asks: CTest setup-assistant-* † | [K13] |

## 10.1 Next up

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Any PC, any graphics driver (high priority) | partial | [hardware.md](hardware.md) says what each kind of hardware does and what was tried | only ever run on the owner's PC; one tester (CachyOS, NVIDIA's driver), the rest in virtual machines: [vm-tests.md](vm-tests.md). A USB image to try it is there ([live-usb.md](live-usb.md), test_live_image.py), started in virtual machines only |
| - a session that can't start: the login screen says so and offers other desktops, simpler starts, Safe Mode, no black screen for ever | done (nested) | login-session.py `KWin never works`, `Safe Mode` ‡, test_session_defaults.py `a_shelf_that_doesnt_start` ‡, tst_login_sessions.qml ‡, SDDM's greeter in test mode | a real driver that fails; other login screens only get the notification in the next desktop |
| - NVIDIA's own driver, AMD, Intel, two cards, none | built | test_session_defaults.py `kwin_starts_before_plasma` ‡ for the choices; facts from KWin's and NVIDIA's sources in [hardware.md](hardware.md) | untested on any such card |
| - only the hardware that is there; GPU memory and load for amdgpu, i915, xe and NVIDIA's driver | done (stand-ins) | tst_hardware.cpp ‡, tst_cclayout.cpp ‡, tst_activitymonitor.cpp `gpuDrivers` ‡, spotlight-actions.test.mjs ‡; nested with a made-up /sys | no laptop and none of those cards tried; accounts from before keep "Not Available" |
| - the installer keeps the driver, desktops, login screen and boot setup it finds | done (fakes) | test_install.py ‡ | the tester's PC |
| Font of the owner's choice, in Appearance | done | shelfkit/src/uifont.h, docs/fonts.md; CTest shelfkit-uifont, test_app_theme.py, tools/dev/fonts-e2e.py (light and dark: shell, titles, apps, lock screen, other apps, and back), long-names.py with a wide, a narrow, a Hebrew and an Arabic font | the login screen can't follow by itself: another user, root's settings (docs/fonts.md). Apps that ask fontconfig only once show it when opened again |
| Icons of the owner's choice, per app and as a set, in Appearance; Clear and Tinted styles | done | shelfkit/src/icons.h, docs/icons.md; CTest shelfkit-icons, settings-iconchooser, tools/dev/icons-e2e.py (light and dark: drop, file panel, set, styles, damaged and hostile files, and back) | a choice belongs to the icon, so two apps with one icon change together; widgets don't follow Clear and Tinted; made from flat pictures, not Apple's layers |
| Music service chosen in the Setup Assistant: YouTube Music, Spotify, Apple Music, None | done (stand-ins) | music-services.sh (29 December, light and dark: question, install, one Music, None), music-apple.py (real Zen, signed out), test_shelf_music.py `Service`, tst_setupflow.cpp, tst_nowplaying.cpp; [music.md](music.md) "Choosing the service" | the real Spotify app was never installed or opened; Apple Music is hidden (`offerApple`) until somebody with a subscription has heard full songs on Linux |
| Jarvis on a local model through Ollama | built | agent/shelf_agent/ollama.py, localturn.py | speed and stability of Vulkan on NVK not known |
| - private: nothing to Anthropic, to a proxy or to Ollama's own cloud, whatever fails | done (stand-in) | test_local.py `Private`: recording servers and Python's audit hook, 9 questions and rewrites in 11 states; e2e_local.py with the real daemon | |
| - Settings > Jarvis > Run Jarvis: On this computer (Ollama), the models, what one can do, the next step when something is missing | done (stand-in) | JarvisLocal.qml, tst_jarvissettings.cpp `localModel`; tools/dev/jarvis-local.sh light and dark: every state, Spotlight's answer, the sheet, Ollama gone; write-replace.sh with JARVIS_BACKEND=ollama | Install, Start and Download with the real pacman, systemctl and ollama |
| - the 20 tasks of M5 with a local model, one command, a list of what it managed | done | agent/tests/local_tasks.py, test_local_tasks.py. Real, 30 Dec 2026: Ollama 0.40.21, qwen3:4b on 3 processor cores, 4,096 tokens of context, in two runs: 10 of 20 managed, nothing ran without an Allow, 49 to 900 s a task | a larger context window, other models, a graphics card |
| - the same sheets; wrong calls, loops, slow answers and a small context window end in words | done (stand-in) | test_tasks.py `LocalTaskSuite` (all scripted tasks), test_local.py `Turns`, `Failures`, `Write` | |
| Ready to be free software | partial | the rows below; own icons, symbols, wallpapers, sounds, account pictures, pointers and mark (docs/icons.md); GPL version 3, KWin effects GPL-2.0-or-later (LICENSING.md) | the names ([names.md](names.md)) and advice about the likeness, both the owner's; nothing is published |
| - a new repository from a clean export, one command, checked with its history | done | [clean-tree.md](clean-tree.md): tools/dev/clean-tree.py `new`, `check`; test_clean_tree.py | a picture cut or recoloured, a traced symbol and private things in words on no list aren't found: somebody has to read it once |
| - changes from there to here and back, with a dry run, nothing replaced silently | done | clean-tree.py `from-clean`, `to-clean`; test_clean_tree.py | only tried with made-up changes |
| - it builds and passes its tests without Apple's files, a stranger can try it in a window | done | tools/dev/try.sh, try-e2e.sh; README.md, CONTRIBUTING.md in packaging/clean-tree/, [jarvis.md](jarvis.md) | a stranger on a fresh Arch following the README |
| - no Apple fonts, none downloaded; Inter and JetBrains Mono in their place | done | tools/apple_fonts.py stays out, clean-tree.py looks for fonts and their addresses; shelfkit-uifont | Zen's and Music's style sheets name SF Pro first and fall back to the system's font |
| Virtual machines on every round (1), packages without Apple's files (6) | done | [vm-tests.md](vm-tests.md): tools/dev/vm/check.py on Arch and CachyOS; virtio, QXL, standard VGA; UEFI and BIOS; 3 GB; install.sh. tools/check-free-packages.py | nothing there shows a real driver's faults; test_symbols.py: a free drawing for every symbol in use; test_no_apple.py |

## 11 Budgets and testing

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| 10 windows: every frame on time, none dropped | partial | "Performance budgets" below | 0 % only for Spaces and stacks |
| Glass within 1.5 ms | done | 0.3 ms, 24 December (budgets.sh) | |
| Shell within 250 MB PSS, session within 1.4 GB PSS, below 1 % CPU | partial | budgets.sh `live` and `nested`, shell-perf.sh, soak.sh. Live on 29 December (r689, 7 h up): shell 144-156 MB, session 672-695 MB, 0.25 % CPU | a day with every panel was 263 MB on 25 December; about 12 less since (own heap), not measured again on the graphics card |
| Spotlight within 80 ms | done | 12 ms, 24 December | |
| Login within 3 s | done | 2.16 s on r583, one login, 26 December | |
| Jarvis's first word | partial | see 7.2 | |
| Nested development, overlay tool | done | kwin-shot.sh, tools/overlay, tst_overlay † | |
| Visual regression against approved pictures | partial | tools/dev/fidelity.py: pass or fail per surface against Apple's stills; glass-equiv.py compares two sets by hand | seven windows and the glass surfaces; not in CI, it needs a GPU. Medium |
| Jarvis suite against the real model | owner | | |
| Laptop with touchpad, battery, backlight; screens of mixed scale | owner | scale-walk.py † 100 to 150 % | hardware |
| After sleep | owner | resume-check.py, sleep-ui.py † | sleep has never worked here: [sleep.md](sleep.md) |

## 12.1 and 12.2 Blind test and thresholds

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Blind test, 30 items | owner | | after M6; a Mac user, matched clips |
| Geometry within 1 device pixel | partial | tools/dev/fidelity-layout.py, pass or fail per edge at 2x: menu bar, menus, Dock, banner, Spotlight, Apps, and the contents of Settings (Appearance, light and dark), Finder, TextEdit's bar, Control Center, Notification Center; the four edges that were 2 px off pass; test_fidelity.py | two edges 1.1 px off (Control Center's backward symbol, Mail's icon in Notification Center), two on a dark still that differs from the light one; reasons in fidelity-layout.json. Settings' other panes and other windows aren't measured |
| Text within 0.5 px, same line breaks | partial | tools/dev/fidelity-layout.py, every letter: menu bar, menus, sidebars, and the contents of Settings (Appearance, light and dark), Finder, TextEdit's bar, Control Center, Notification Center, banner, Spotlight | seven pieces of text have a letter 0.6-0.9 px off or stand 0.5 pt too high, one Apple caption is off its own middle; listed in fidelity-layout.json. Rows that stand elsewhere because Shelf's list differs are judged by their spacing. |
| Solid colours within ΔE 1.5 | done | tools/dev/fidelity.py: 62 places in 7 windows at 2x, all pass; test_fidelity.py | only Calculator in Dark; sidebars let the wallpaper through and aren't compared; a tag's green beside a file name is paler on Apple's (93 210 122), the other six there are unknown |
| Glass: mean 4, 99th percentile 16 levels | partial | tools/dev/fidelity.py, every pixel of the places in desktop-shading.py and center-shading.py. Mean / 99th percentile: light menu 3.2 / 11 (was 4.0 / 10), dark menu 3.9 / 12 (was 5.5 / 14, too blue), light Dock 1.9 / 15, dark Dock 1.8 / 15, banner 1.9 / 5. Menus over ten more backdrops: SPEC-desktop-motion.md 8. Labels: text-contrast.py ‡ | **over**: centre panels 3.7 / 21 (was 4.2 / 26), where Apple's own white labels fall under 4.5:1 and in one corner; light Control Center 33 / 69 (darker on purpose [K17]). Dark Control Center only from a recording: 3.4 / 32. No dark banner |
| Shadow within 1 % | done | 0.4 % | |
| Motion within 2 % and 8 ms | partial | SPEC-desktop-motion.md 18; motion-check.py with MOTION_SLOW=8: menu bar 1.0-1.8 % and 150-154 ms (150), Notification Center 1.0-1.3 % and 296-302 (300), Control Center tile 0.9-1.1 % and 192 (190), magnification 0.5-0.7 %; no motion loses its start any more | measured slowed down and drawn in software; not again at 240 Hz on the graphics card. The panel of the Control Center tile is only looked at. What has no recording is an estimate |
| Interrupted motion like the recording | owner | turns round without a jump (motion-check.py) | no recording shows Apple's |
| Sounds in the same frame | done | sound-timing.py ‡, 12 times each, sound after the picture (median): volume HUD 5.7 ms, banner 2.7, screenshot 9.3; none missed | known to 5 ms for the sound and 17 ms for the picture (60 Hz, software, nested), so not proven to one frame at 240 Hz; not measured at the real speakers |

## 12.3 Behaviours

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| **Typing**: tracking and optical sizes by point size | done | tokens `trackingPerMille` | |
| Emacs keys | owner | typing-e2e.py † sends keyd's chord | needs `shelf-keyd-appd`, 5.10 [K10] |
| Double and triple click | done | typing-e2e.py † | |
| Rectangular selection in Terminal with Opt | done | terminal-profiles-splits ‡ | mouse events in the test, not keyd's Opt |
| Accent popover, Emoji & Symbols | done | typing-e2e.py †, emoji-e2e.py †; in every app's Edit menu: apps-menus-e2e.py `emoji` | look is an estimate |
| The same in other apps | partial | Emoji: GTK and Qt †. Accents: a prototype, not shipped ([input-method.md](input-method.md)) | large |
| Smart quotes, dashes, capitals, spelling | done | typing-e2e.py †, [typing.md](typing.md) | |
| **Controls**: no hover, pressed, default button, pop-up over its item, switches, focus ring, inactive windows, tooltips | done | tools/dev/controls-e2e.py: `RESULT ok` | "Keyboard navigation" off leaves Tab to text fields and lists, in open apps too (settings-rows.py `nav` ‡, shelfkit-keyboard-access †). It is on unless somebody turns it off; a Mac's is off |
| **Lists**: inset selection, grey without focus, type to select, folding sections | done | same; Finder's type to select is here already (TypeSelect.qml) | |
| Lists and sidebars in Finder: select, type to select, rename, rubber band, grey selection behind, sections that close | done | tools/dev/finder-habits.py, light and dark; CTest finder-core | Cmd+Z waits for running jobs and is shared with the desktop: undo-busy.py |
| The desktop: select, Cmd+click, type to select, rename, Cmd+Y | done | the same script | no Use Stacks |
| **Scrolling**: overlay bars, setting, momentum, rubber band, click in the bar | done | same | |
| **Menus**: mouse-down, drag through, safe triangle, blink, Option, typing, arrows | done | same; the blink is here already: shelfkit-menublink † | |
| **Windows**: resize band and cursors, cascade, snapping, slow Genie | done | window-habits.py † | |
| Double-click an edge: only that edge goes to the screen's | done | kwin/effects/glass/resizekeys.cpp; tools/dev/resize-keys.py: Wayland, X11 and windows with their own frame, smallest and largest size kept | stays below the menu bar and above the Dock |
| Opt-resize from the centre, Shift-resize keeps the proportions | done | the same; the keys count during the drag too. A resize without them is KWin's alone: same sizes and as many steps with shelf-glass unloaded (RESIZE_BARE=1) | |
| Proxy icon, Cmd+click on the title, rename and move from the title | done | apps/common/widgets/documenttitle.cpp, SafeSave::move (never replaces a file); tools/dev/document-title.py for TextEdit and Preview, CTest textedit-window; dragged as the file (proxy-drag.py): Finder moves or copies it and the window follows, the Trash refuses it, unsaved text is saved first, an edit nobody saves by itself dims the icon | Finder's own title and third-party apps have none |
| Dot for unsaved changes, Cmd+D for Don't Save | done | unsaved-dot.py † | |
| Small panels and alerts in Shelf's look, Return and Esc, Return never erases | done | apps/common/widgets/panelstyle.cpp (Select Line, Adjust Size, the inspector); tools/dev/dialogs.py, light and dark | |
| Alerts: icon, bold title, text, stacked buttons | done | ShellAlert.qml, alert.cpp, JobAlert.qml, captures of users-e2e.sh † | two short buttons share a row, as in Apple's Empty Trash [K14] |
| Opt+Cmd+W, Opt+Cmd+M | done | window-habits.py † | |
| **Hangs**: wait cursor, red "(Not Responding)" | done | hung-apps.py † | |
| No KDE, Qt or GTK dialog | partial | see M4 | KWallet |
| Password prompts, low battery, "Background Items Added", disk almost full | done | polkit and network sheets †; system-notices.py ‡, tst_systemnotices ‡ | low battery only against a stand-in for UPower: his PC has none |
| **Pointer**: shake, size, colours | done | shake-pointer.py †, pointer-settings.py † | shake never tried with a real mouse |
| **Sound**: alert volume, interface sounds, feedback, start-up | done | sound-settings.py (26 December), tst_settings `soundEffects` † | |

Two fingers from the right edge of the touchpad: libinput reports them as scrolling, and KWin passes on the distance, the direction and
where the *pointer* is, never where the fingers are (`PointerAxisEvent`; swipes start at three fingers, and those and holds carry only
a finger count). Any sideways scroll would look the same. It would take raw touchpad events or a patched KWin, so it isn't built.

## 12.4 States

| Dimension | Status | Evidence | Open |
|---|---|---|---|
| Light, Dark, Auto live | done | scale-walk.py †, clock-jump.py | |
| Glass slider: clear, default, tinted | partial | tint range measured on ms-liquid-glass-slider-comparison.png (let through against the default: Apple 1.26 / 0.64, Shelf 1.31 / 0.69, was 1.62 / 0.38); test_fidelity.py; labels 4.5:1 at both ends (text-contrast.py) | the pack's Style-Clear and -Tinted stills show the icon style, not the slider; Apple's clear glass hardly blurs, Shelf's does; on light banners the clear end stops at the default for the labels; Dark and the Dock at the ends have no still. Medium |
| Active, inactive, full screen | done | | |
| Control states | done | | |
| Reduce Transparency, Increase Contrast, Reduce Motion, larger pointer | done | AccessibilityDisplayPane.qml, reduce-motion.py, pointer-settings.py † | |
| Differentiate Without Colour | done | tag-shapes.py ‡ | Finder's tags; elsewhere a word stands beside the colour |
| Zoom with Ctrl and scrolling | done | settings-round.py ‡ | off by default: Ctrl and the wheel then no longer reach apps |
| Accents | done | above | |
| Custom highlight colour | done | settings-round.py ‡ | Shelf's own apps; folder colour is there too |
| 1x, 1.25x, 1.5x, 2x | done | scale-walk.py up to 1.75 and at 2x (app windows, Terminal's blocks), settings-shots.sh at 2x; panel-fit.py: every panel and menu inside 1024 x 640 at 1x, 1.25x and 2x, 1280 x 720 and 1024 x 640 at 1.5x, 1440 x 900 at 2x; the pictures at 2x compared with those at 1x: nothing moved, nothing only scaled up | in a nested KWin, not on a real 2x display |
| Empty, first launch, error, offline | done | app-states.py, below | |
| Right-to-left text, very long names | partial | tools/dev/long-names.py, light and dark: no text cut without an ellipsis, none over another, tools/dev/right-to-left.py (Hebrew, light) | Mirrored when the system's language is written right to left: menu bar, menus and submenus with their arrow keys, Dock with its drag and keys, banners, Notification Center, ShelfKit's MenuList, SectionChevron and Scroller. Not mirrored: Control Center's tiles (it only opens at the left), Spotlight, Apps, widgets, a stack's fan, the apps' own windows, title bars with their buttons (KWin), desktop icons, login and lock screen. Shelf has no Hebrew or Arabic translation |

## 12.5 to 12.7 Third-party apps, backlog, reference pack

| Requirement | Status | Evidence | Open |
|---|---|---|---|
| Fair comparison: Firefox on Shelf against Firefox on macOS | owner | | part of the blind test |
| Recordings (banner leaving, Notification Center, Control Center tile, Cmd+Tab, stacks, magnification, menu bar, zoom, full screen) | owner | shot list: SPEC-desktop-motion.md 19. Cmd+Tab, magnification, menu bar, zoom and full screen have since been measured on public recordings, some of macOS 26 | a Mac |
| Dark stills of Control Center and banners | owner | same list, item 20 | a Mac |
| Chevron; tiling blur; Definition card; Switch User; TextEdit spelling | done | menubar-items.py †, tile-preview.py †, tst_dictionary †, users-e2e.sh †, typing-e2e.py † | Switch User never with a second real login (owner) |
| Music's tile; screen saver | done | above | |
| Control Center slots | done | cc-tiles.py † | |
| Activity Monitor GPU and Energy labelled honestly | done | activity-monitor-ui † | |
| Pop-up rows for screen readers | dropped | Qt's limit | |
| Stills in every state of 12.4 at 2x and 1x | partial | 156 stills, nearly all light, 2x and at rest | dark, 1x, pressed and disabled (owner) |
| Written measurements | done | five SPEC-*.md under web/27, SPEC-dark.md, login/SPEC.md | Finder, Settings, alerts and Notification Center have none of their own. Medium |
| macOS version of each capture | partial | recordings: yes; stills: "macOS 27 library" | small |

## Contradictions

Where the spec disagrees with itself or with Apple's pictures. Nothing was changed because of them.

| | The spec says | Against | What Shelf does |
|---|---|---|---|
| K1 | 4.1, 9.1: Apple's files untracked, CI fails otherwise | .gitignore and tools/check-assets.sh track them on purpose; packages are built from them | tracked |
| K2 | 4.3, 5.2, 5.3: lights 12 px at 20 px, first at 20; radius 12, menus 8, Dock 22; title 28; blur 40; dark accent #0A84FF | stills of 27: 14 at 23, first at 16 or 26; 15, 11, 20; 32; blur 17 on another scale; #007AFF | the stills; section 2 calls the numbers starting points |
| K3 | 4.3: menus fade 120 ms, windows from 0.92 in 200 ms, damping 0.85, Genie 450 ms | recordings of 27: menus are there in one frame, windows from 0.98 in 260 ms, damping 1, Genie 500 ms | the recordings |
| K4 | 5.1: 24 px, chevron, order clock, Siri, Control Center, Spotlight, battery, Wi-Fi | stills: 28 px and clock, Control Center, Wi-Fi, battery; 12.6: no chevron | 28 px, no chevron, Jarvis beside the clock |
| K5 | 5.4: one card 680 × 52 at 22 % | stills: pill 520 × 86 at 16 % and a panel of its own; his wish: centred | the stills' shape, centred |
| K6 | 5.5: popover 320 px, 16 radius; AirDrop as KDE Connect | still: floating tiles; section 0: AirDrop dropped | tiles, Tile Windows in its place |
| K7 | 5.7: full-screen glass, category tiles, view switches (section 2 points to 5.8 for it) | still: pill and panel, a row of categories | the still, without the switches |
| K8 | 6.8: player in the toolbar; New, Made for You | still: a capsule at the bottom, neither entry (a library without Apple Music) | the still for the player (gg-musicpage) |
| K9 | 7.3: glowing edge round the screen | recordings of 27 and 07-siri-pill.webp: only the pill | the pill |
| K10 | 12.3: physical Ctrl doesn't clash with the Cmd layer | 5.10 sends Cmd+A as Ctrl+A: it does | keyd tells them apart per app, with `shelf-keyd-appd` |
| K11 | 5.6, 5.13: to-do widget, Use Stacks, Quick Note corner | 12.6: 1.1 | not built |
| K12 | 6.3: LibreOffice for Office files | table in 6: a sandboxed reader | the reader |
| K13 | 3, 5.3, 5.4, 5.6, 5.8, 9: shelf-wm, TabBox, KRunner, libnotificationmanager, libvterm, python-anthropic, an agent in C++, a first run that writes; after 1.0: TextEdit, Calculator, per-display Spaces | section 0 and 7.1: replaced, or shipped already | section 0 |
| K14 | 12.3: alert buttons stacked at full width | still of Empty Trash: two side by side | two short ones side by side, else stacked |
| K15 | 1, 8, 11: 1440p at 200 Hz, 5 ms | his main screen: 1080p at 239.76 Hz, 4.17 ms | budgets at both |
| K16 | 0: wallpaper screen saver dropped | 2, 5.13, 12.6: restore it | built (docs/screen-saver.md) |
| K17 | 12.2: glass within 4 levels of Apple's | Shelf's own rule in design/tokens.json (`$clearDim`): white labels at 4.5:1 or better; on Apple's bright tiles they are well under that | Control Center darker than Apple's over bright wallpaper |

## What is left without the owner, most noticeable first

**Phone (1 January, [phone.md](phone.md)):** the signed app was tried against the real service in an emulator: pairing, notifications, texts,
files, clipboard, pages, calls, Now Playing, screen, camera, scan. 73 service tests pass under ASan/UBSan and in the unit's sandbox. Open: a
real phone and real Wi-Fi; Focus and the PC's own players on the phone (only the phone's half is there, its switch is grey).

**A hanging KWin** is ended and replaced (`shelf-kwin-rescue`, [hardware.md](hardware.md)): shown in the VM, and with a real killed channel on 1 January: killed at
09:24:35, KWin ended at :45, a new one at once; shell, Settings and Phone reconnected, Zen crashed.

Counted on 28 December, with every branch merged up to noon.

The next features are in 10.1 of the spec. Of what was planned before, this is open:

1. Column view with 10,000 files at 240 Hz on the graphics card. Done meanwhile: hiding the menu bar, sound timing (sound-timing.py), the shell's stall at a restart (restart-stall.py).
2. Right to left: the shell is mirrored; the apps, Control Center, Spotlight, login and lock screen are not. He uses none.
3. Accents in other people's apps (tools/input-method). Large.
4. Memory: within both budgets on his desk ("29 December: the whole session" below). What is left there changes something he would notice.

## Needs the owner

- `sudo systemctl enable --now shelf-keyd-appd`, then Cmd+C in another terminal, Cmd+[ in the browser, Ctrl+A in a Shelf field.
- Install the packages after each merge. Cmd+D in Terminal: the line `shelf-firstrun` prints.
- Sleep: the setting and the test in [sleep.md](sleep.md). The clock after Windows: [clock.md](clock.md).
- A second boot entry with `nouveau.atomic=1`.
- Decisions: Apple's files in git (K1); kwallet-pam; CI minutes; wake word; whisper.cpp and piper; natural scrolling for the mouse.
- Accounts: Jarvis against the real model, once with Screen on; Music signed in; the Mesa report.
- Hardware: touchpad, printer, second user, a server for Finder, HDR display, fingerprint reader, a laptop.
- A Mac: recordings and dark stills (SPEC-desktop-motion.md 19), 1x stills, the blind test.
- His working day (M1), his eyes (M2), the 14 days (M6).

# Measurements and notes

Kept from the earlier audits; not measured again for this one.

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

Mission Control: in four more runs 2 to 4 of 7 rounds were at 8.34 ms, with the installed r545 as often as with this branch. 30 December: with two displays each one
also drew the other's Dock, on top of its own; that is gone (mc-dock.py). mc-bench.py, 24 windows, two displays, without the graphics card, 8 rounds: 7 % less CPU
time a frame, which there is mostly drawing. Not measured on a card yet, so the row above stands; with one display nothing is won. In Control Center, its tile and Notification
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

### 29 December: the whole session

**Read from the owner's session** (r689, NVK, real graphics card; only /proc read; up 5 to 7 hours). Private = private dirty.

| Process | Budget | PSS | private | What it is |
|---|---|---|---|---|
| shelf-shell | 250 | 144-156 | 114-116 | heaps 97 (about 45 of a fresh shell's are Qt's and Shelf's: QML types and objects 21, pictures, glyphs and shaders 12, scene graph 6; the rest is the driver), QML's JavaScript 7, Shelf's code 9, Qt's 8, the driver's 7, fonts 7, other libraries 8 |
| portal | - | 28 | 18 | QML engine 6, Finder's and Poppler's code; no dialog shown yet |
| polkit agent, net agent | - | 19 each | 14 each | QML engine with the dialog checked and ready: 4 of 7 MB heap |
| shelf-agent | - | 22 | 19 | Python |
| KWin | - | 275 (RSS) | hidden by the kernel | 126 anonymous, 135 files, 14 shared |
| Xwayland, ksecretd, portal-kde, kded6, PowerDevil | - | 30, 24, 19, 18, 17 | 22, 14, 14, 11, 11 | not Shelf's |
| **Session** | 1434 | 672-695 | | |

**Leak or level?** Level. Over two hours the live shell went up and down between 144 and 156. In soak.sh (eight hours of use, with
a heap profiler) what Shelf and Qt allocate stood at 83-86 MB from the third hour on (10 more for seconds after a new wallpaper); a fresh shell has 44, and one with every
panel closed again for ten minutes 56.

These need the software renderer, because the graphics card was off limits: there textures and window buffers are main memory (a shell
with every panel kept shows 1160 MB PSS), so such totals say nothing about the budget. Only differences between two builds count, and the
heap without the driver's part, which is the same on the card.

| Done | Before | After | Runs |
|---|---|---|---|
| Closed panels give up the lists Qt uploads by (surfacememory.cpp): own heap with every panel kept | 85 | 73 | one soak each, 18 samples |
| the same, glibc's heap in use, no profiler | 1312, 1290, 1286 | 1304, 1277, 1276 | three soaks each |
| the same, PSS of the shell (software) | 1174, 1160, 1157 | 1157, 1138, 1154 | the same soaks |
| Portal after three Open dialogs, PSS (software): fonts opened the shell's way | 61.6, 60.2 | 54.5, 54.3 | two each |
| Finder with one window, PSS (software): the same | 131.9, 129.2 | 113.9, 120.4 | two each |
| net agent's and polkit agent's dialog, PSS (software): the same | 86, 86 | 81, 80 | mean of two |
| Settings after ten panes, PSS (software): the same | 157-166, median 161 | 143-152, median 149 | five each, in turns |
| App Store, demo catalogue: the same | 130-138, median 135 | 116-122, median 120 | five each |
| Jarvis with one conversation: the same | 120-128, median 123 | 110-118, median 112 | twelve each |

Nothing else changed: panels opened again after they gave up their textures take as long as before (Spotlight 13.9 -> 13.6 ms, Control
Center 23.7 -> 23.0, Notification Center 18.7 -> 18.4, Apps 20.1 -> 18.0, Apple menu 25.8 -> 24.7; medians of three runs of ten), and so
does the CPU time; the first openings of all 18 panels add up to 1013 and 1009 ms (medians of six runs, same compiler flags); the login bench gives 999 and 998-1017 ms. Finder, the Open panel and both dialogs are the same pixel for pixel,
light and dark; kept-panels.py now compares kept panels with new ones. The linked shaders are put back after the lists go, because the
only call that empties the lists drops them too.

Tried or looked at, and left out:

- malloc_trim after the start of the portal and the agents: 0 MB.
- Dropping decoded app icons after ten minutes: 5 MB, only until the Apps view has been opened three times, and its icons would pop in.
- Dropping the Dock icons' copy in main memory (3 MB): decoded again on the render thread when a display comes back or an icon is dragged.
- Building the agents' and the portal's QML engine only for the first dialog: about 5 MB each, but that dialog comes later, and an
  agent would no longer know at login that its dialog loads.
- The driver's share can't be broken down without a profiler on the graphics card.

**Vulkan instead of OpenGL** (`QSG_RHI_BACKEND=vulkan`, no code needed) would take another 65-75 MB off: 206 RSS in the
second row, 190 in the third. Not switched on: every opening takes 10-15 ms longer and the first one of a panel twice as
long, and it was only tried in the nested session.

RSS counts shared pages in full: about 130 of the 243 fresh are library code and fonts that KWin and the other Qt apps have
in memory anyway. Proposal, the owner decides: keep 250 MB, as **PSS**, after use.

## Settings rows that are greyed out

Built on 29 December, each clicked in a nested session with what it does checked (tools/dev/settings-rows.py, light and dark):
Badge application icon, Displays have separate Spaces, notifications when mirroring or sharing the display (a real recording; mirroring
only by unit test), Keyboard navigation, Text Replacements (TextEdit and Jarvis' longer fields, not other people's apps), Night Shift
until tomorrow, Set time and date automatically (against a stand-in for timedated; the real password dialog wasn't tried).

Built on 1 January, tried with stand-ins only, light only (tools/dev/settings-rows.py gif, wall, battery, speech, hover; displays-hdr.py):
Auto-play animated images (WebP needs qt6-imageformats), Show on all Spaces off (a picture per Space; one display tried), battery history
(no laptop tried), notifications when the display is sleeping (no sleeping display tried), VoiceOver through Orca and Read & Speak through
speech-dispatcher (neither was ever heard), Hover Text (Settings and TextEdit; not in Qt's text fields with several lines), a display's
color profile (no real display tried).

| Row | Why it is grey | What it would take |
|---|---|---|
| Accessibility: Voice Control | nothing listens for it | large: speech recognition and names for everything on screen |
| Accessibility > Zoom: trackpad gesture | KWin's zoom has none | KWin work and a touchpad |
| Battery: Charging | a limit is written by root | a small root helper with polkit, and a laptop |
| Displays: Advanced… | there are no more options | - |
| Battery: Options… | there are none | - |
| Battery and Displays: help button | there is no help book | a help book |
| Focus: Share across devices, Focus status | nobody to share with | - |
| General: AirDrop & Continuity | Apple devices only | - |
| Mouse: More Gestures, Smart zoom | a Magic Mouse's surface | - |
| Trackpad: More Gestures | the gestures are fixed | KWin work and a touchpad |
| Trackpad: Look up, Smart zoom | there is no such gesture | a touchpad; Look Up needs the word under the pointer as well |
| Desktop & Dock: Stage Manager | not built | large (KWin) |
| Wallpaper Engine wallpapers (owner, 30 Dec) | built (docs/wallpaper-engine.md); tst_livewallpaper and a stand-in player in a nested session | the real player and a real graphics card are untried |
| Keyboard: Press Globe key to | PC keyboards don't send it | - |
| Users & Groups: Add Group… | the accounts service has no groups | a root helper |
| Users & Groups: Automatically log in as | SDDM's file belongs to root | a root helper; it is a way in without a password, so his decision |

Grey only while something is missing: Low Power Mode (power-profiles-daemon), Users (accounts service), Spotlight's index (Baloo),
a display's brightness and mode, devices that aren't plugged in.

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
