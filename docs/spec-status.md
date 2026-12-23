# Spec status: IDEA.md against the code

Audit of every requirement in IDEA.md (M0..M6) on branch `gg-spec`, read from the code, not from older notes.
Status: **done**, **partial**, **missing**, **dropped** (deliberately, with the reason). "Owner" = needs hardware,
sudo, an account or a decision. Line numbers are those of the audited commit (4059de2); items finished on this branch
name their test. gg-apps3 owns Settings > Wi-Fi, the About panels and the fallback menus; gg-motion5 owns Genie, Dock,
window, Mission Control, sheet and Quick Look motion: those are only recorded here.

## Milestone gates

| Gate | Status | What is left |
|---|---|---|
| M0 nouveau+NVK at 200 Hz, tokens, importer, empty session, Hyprland still works | partial | Works on the owner's PC (KWin on NVK, 200 Hz). CI state not checked here; its "no Apple assets" step contradicts the tracked asset folders (.github/workflows/ci.yml:25). There is no Hyprland session on the current install to re-check |
| M1 a full working day with third-party apps | partial | Owner sign-off. Found by this audit: Cmd shortcuts in terminals sent Ctrl+C (5.10), no status-item icons (5.1), no Dock badges or file drops (5.2) |
| M2 side-by-side eye test of menu bar, Dock, Control Center, Spotlight | partial | Owner's eye test. Two of Spotlight's four scopes (Actions, Clipboard) were empty |
| M3 all gestures 1:1 at 200 Hz | partial | Code is there and driven by injected gestures (tools/dev/gesture.py:13); needs a touchpad (owner) |
| M4 no KDE UI from any Shelf surface | partial | docs/m4-no-kde-ui.md: open are KWin's "not responding" dialog and the KWallet prompt; several Settings panes missing |
| M5 Jarvis does 20 scripted tasks with correct confirmations | done (mock) | 42 scripted tasks pass against the mock API and the fake CLI (agent/tests/test_tasks.py:233). Never run against the real model (owner's account) |
| M6 daily-use bar: 14 days, zero shell crashes | missing | Needs the 14 days. Shell RAM is over budget (394 MB measured live, budget 250) |

## 2 Design target

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Glass material, four layers | done | kwin/effects/glass/glass.cpp, design/tokens.json `glass` | |
| Liquid Glass slider drives every surface | done | shell/Main.qml:35, apps/settings/qml/panes/AppearancePane.qml:13 | |
| One window radius, compositor clips all | done | kwin/effects/glass/glass.cpp:217, decoration/shelfdecoration.cpp:136 | |
| Active / inactive shadows | done | decoration/shelfdecoration.cpp:78 | |
| Unified toolbars, sidebars | done | apps/finder/qml/Toolbar.qml, apps/settings/qml/Toolbar.qml (per app, not one shared component) | |
| Menu glyph allowlist | done | shell/menubar/Menus.js:2 | |
| Wallpaper animates on unlock | missing | no unlock animation in themes/lockscreen | 5.9 |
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
| GTK 3 theme, libadwaita colours, Kvantum theme | partial | generated and installed (themes/CMakeLists.txt:3) but nothing selects them | opt-in apply step; owner OK, it edits ~/.config |
| Flatpak overrides so apps see the theme | missing | no `flatpak override` in the repo | same step |

## 5.1 Menu bar

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Apple menu, app menu, real menus, fallbacks | done | shell/menubar/Menus.js, shell/backend/appmenu.cpp | |
| App menu > About | missing | falls through to "not wired yet" (shell/menubar/MenuPopup.qml:161) | gg-apps3 |
| Services submenu | missing | shell/menubar/Menus.js:49 is always disabled | |
| Help search | done | shell/menubar/MenuPanel.qml:17 | exported menus only |
| Status-item (tray) icons | missing | no StatusNotifier code | **this branch** |
| Clock options | partial | fixed format (shell/menubar/MenuBar.qml:218) | 24 h, date, seconds |
| Cmd+drag reorder, overflow chevron | missing | shell/menubar/MenuBar.qml:139 is a fixed row | |
| Shown over full-screen apps at the top edge | missing | the bar stays on the `top` layer, under full-screen windows | |
| On every display | done | shell/Main.qml:91 | |
| Ctrl+F2 keyboard access | partial | menus walk with arrows; no Ctrl+F2 shortcut is registered | |

## 5.2 Dock

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Position, magnification, sections, recents, stacks, Trash, auto-hide | done | shell/dock/Dock.qml, shell/tests/tst_docklayout.cpp | |
| Launch / attention bounce, minimized tiles | done | shell/dock/DockItem.qml:101 | gg-motion5 |
| Context menu | partial | shell/dock/Dock.qml:296; no Option = Force Quit | |
| Drop a file on an app or on the Trash | missing | no DropArea in shell/ | **this branch** |
| Badges and progress (LauncherEntry) | missing | no com.canonical.Unity code | **this branch** |
| 200 fps magnification | done | measured live at 200 Hz | |

## 5.3 Windows and switching

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Traffic lights, title band, corners | done | decoration/shelfdecoration.cpp | |
| Green button: full-screen Space | done | kwin/effects/missioncontrol/package/contents/ui/main.qml:126 | |
| Green button: hover tile menu | missing | no tile code in decoration/ | |
| Cmd+Tab with Q / H; Cmd+` | done | shell/backend/shellstate.cpp:178 | Down = that app's windows is missing |
| Hide, Hide Others | done | shell/backend/windows.h:80 | |
| Drag to edges with a glass preview | partial | KWin tiles, but the preview is Plasma's outline (KDE UI) | **this branch** |
| Ctrl+Opt+arrows tile | missing | KWin's tiling keys are Meta+arrows, which keyd turns into Home/End | **this branch** |

## 5.4 Spotlight

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Pill, apps, files, calculator, conversions, web, Ask | done | shell/spotlight/Spotlight.qml | |
| Actions scope | missing | shell/spotlight/Spotlight.qml:24 yields no rows | **this branch** |
| Clipboard scope | missing | shell/spotlight/Spotlight.qml:25 yields no rows | **this branch** |
| System Settings results | missing | only `apps`, `files`, `calc`, `web`, `ask` kinds | **this branch** |
| Ranking by usage | missing | AppsModel::score has no usage term | **this branch** |
| Cmd+C copies, Cmd+Up/Down jumps sections | missing | shell/spotlight/Spotlight.qml:152 | **this branch** |
| Mic button starts dictation | missing | shell/spotlight/Spotlight.qml:149 | **this branch** |
| Definition card, file preview pane | missing | | a dictionary package |

## 5.5 Control Center

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Grid, Edit Controls, Wi-Fi join, Bluetooth, outputs, Now Playing | done | shell/tests/tst_cclayout.cpp, tst_netmock.cpp | |
| Display brightness | done | shell/backend/brightness.h:6 | DDC access is KWin's |
| Inert tiles | partial | hidedock, mirroring, screenshot, lockscreen and others draw but do nothing (shell/controlcenter/CCControl.qml:102) | **this branch** for those with a real action |
| AirDrop (KDE Connect) | dropped | shell/controlcenter/CCControl.qml:64 is decoration; Continuity is a non-goal | |

## 5.6 Notifications and widgets

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Server, banners, grouping, actions, per-app options | done | shell/tests/tst_notifications.cpp | |
| Inline reply | missing | advertised but not implemented (shell/backend/notifications.cpp:31): apps offer a Reply that can't work | **this branch** |
| Swipe a banner away | missing | no DragHandler in shell/notifications/ | |
| Widgets and gallery | done | shell/tests/tst_widgets.cpp | no to-do widget |
| Custom Focus modes | missing | apps/settings/qml/panes/FocusPane.qml:27 | |

## 5.7 Apps, 5.8 Mission Control

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Apps view, categories | done | shell/apps/AppsView.qml | F4 left to apps on purpose |
| Move to Trash (uninstall) | missing | | PackageKit (owner) |
| Mission Control, Exposé, Spaces, full-screen Spaces | done | kwin/effects/missioncontrol | |
| Displays have separate Spaces | done | session/xdg/kwinrc:30 (KWin 6.8 made it possible) | |

## 5.9 Boot, login, lock

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Plymouth, SDDM and lock themes | done | themes/, CTest lock-screen-unlock-flow | |
| Now Playing on the lock screen, notification previews | missing | no MPRIS in themes/ | |
| Unlock animation | missing | | |
| Fingerprint | partial | greeter accepts non-interactive authenticators | reader (owner) |

## 5.10 Keyboard, 5.11 pointer

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Cmd layer | done | keyd/base.conf, CTest keyd-base | owner's /etc copy is older |
| Terminals: Cmd+C is copy, not SIGINT | missing | keyd/apps.conf was never loaded: nothing starts a mapper, and keyd's socket is closed to the user | **this branch** |
| Browser and game exceptions | missing | same | **this branch** |
| Gestures | done | kwin/effects/glass/shellgestures.h:2; no right-edge swipe for Notification Center | touchpad (owner) |

## 5.12 Screenshots, 5.13 desktop and HUDs

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Cmd+Shift+3 / 4 / 5, names, sound, thumbnail | done | shell/tests/tst_screenshots.cpp | |
| Screen recording | missing | apps/screenshot/Main.qml:311 | PipeWire capture + encoder |
| Thumbnail click = Markup, drag = drop anywhere | partial | shell/screenshot/Thumbnail.qml:61 opens the default app (Zen on the owner's PC) | |
| Files on the desktop | missing | shell/desktop/Desktop.qml:7; screenshots land in ~/Desktop, where nothing shows them | **this branch** |
| Hot corners, HUDs | done | kwin/effects/glass/hotcorners.cpp, shell/hud/Hud.qml | no Quick Note |

## 6 Apps

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Finder: four views, tabs, tags, Get Info, Go to Folder, Trash, Applications | done | apps/finder/tests/tst_finder.cpp | |
| Finder: Connect to Server (Cmd+K) | missing | no such command in apps/finder | |
| Finder: spring-loaded folders | missing | DropAreas only highlight (apps/finder/qml/IconView.qml:141) | |
| Settings panes | partial | apps/settings/qml/Panes.js:4 | missing: Software Update, Login Items, Sharing, Startup Disk, Printers; Users is read-only |
| Settings: x-shelf-settings:// links, search of every label | missing | search covers titles and keywords (apps/settings/qml/Panes.js:70) | |
| Quick Look | partial | apps/quicklook/tests/tst_quicklook.cpp | no Office files, no Space in Open/Save panels |
| Preview | partial | rotate, crop, resize, export, markup in apps/preview/src | signatures (apps/preview/src/previewwindow.cpp:243), PDF page editing, forms |
| Open / Save panels | done | portal/tests/tst_portal.cpp | |
| Terminal | partial | konsolepart instead of libvterm (dropped: no gain); tabs | profiles, split panes |
| Activity Monitor | partial | apps/activity-monitor | GPU history and energy have no data source |
| App Store | partial | Flathub works; apps/appstore/src/packagekitbackend.cpp:15 | PackageKit (owner) |
| TextEdit, Archive Utility | missing (1.1) | Finder opens archives itself; plain text opens in the browser | |
| Calculator | done (Basic, 1.1) | apps/calculator/tests/tst_calcengine.cpp | |

## 7 Jarvis

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| Daemon, streaming, spend cap, fast path, tiers, undo, MCP, memory, history | done | agent/tests/ | |
| anthropic SDK | dropped | stdlib HTTPS; a Claude plan through the official CLI is the default | |
| Voice | partial | agent/shelf_agent/voice.py:6, push-to-talk | whisper.cpp, piper and models (owner installs) |
| Wake word | missing | agent/README.md "Not built yet" | |
| Screen awareness | missing | agent/shelf_agent/engine.py:241 | |
| Ask Jarvis on selected text and images | partial | Write with Jarvis everywhere; Ask only on Finder files | |

## 8, 9, 11 GPU, packaging, budgets

| Requirement | Status | Evidence | Needed |
|---|---|---|---|
| GPU switch, verify, rollback | done | tools/gpu/, docs/rollback.md | |
| Glass quality levels, auto | done | kwin/effects/glass/glass.cpp:829 and `Quality=auto` | |
| Packages, rebuild hook, install.sh, VM harness | done | packaging/arch/shelf/PKGBUILD, tools/vm/ | |
| shelf-firstrun writes settings | dropped | only reports; the Setup Assistant asks instead | |
| Shell idle RAM 250 MB | missing | 394 MB RSS measured live | profile images and per-screen surfaces |
| Overlay compare tool (50% over the live surface) | partial | tools/dev/compare.py compares images side by side | |
