# M4 gate: no KDE UI reachable from a Shelf surface

Audit of every place a Shelf session could still show a KDE (Breeze/KWidgets) dialog, with what Shelf does instead.
Static wiring is checked by `tools/tests/test_no_kde_ui.py`; the dialogs themselves by portal/, apps/polkit-agent/
and apps/finder/ tests. Status: **fixed** = a Golden Gate surface replaces it; **off** = disabled in Shelf sessions;
**n/a** = not installed / not reachable; **open** = still KDE, see Remaining.

| Source (KDE UI) | Status | Shelf replacement / fix | Where |
|---|---|---|---|
| File Open/Save dialogs (xdg-desktop-portal-kde, KDE file dialog in Qt/GTK apps) | fixed | xdg-desktop-portal-shelf (Finder's views in panel mode); `PLASMA_INTEGRATION_USE_PORTAL`/`GTK_USE_PORTAL` | portal/, session/xdg-desktop-portal/kde-portals.conf, session/startshelf |
| Open With (AppChooser), Access, Account, Wallpaper, Screenshot, DynamicLauncher portal dialogs | fixed | same backend | portal/src/dialogs.cpp, screenshot.cpp |
| Polkit authentication (polkit-kde-authentication-agent-1) | fixed | shelf-polkit-agent (Golden Gate password alert); plasma-polkit-agent skipped by a drop-in | apps/polkit-agent, session/systemd/ |
| Logout / Restart / Shut Down (ksmserver-logout-greeter via org.kde.LogoutPrompt: power button, Ctrl+Alt+Del, Plasma SessionManagement) | fixed | the shell owns `org.kde.LogoutPrompt` `/LogoutPrompt` and shows its session alert: "Are you sure you want to shut down your computer now?", 60 s countdown, "Reopen windows when logging back in" (ksmserverrc `loginMode`), Cancel / Shut Down | shell/backend/shellstate.cpp, shell/session/SessionDialog.qml |
| Finder KIO conflicts (RenameDialog), skip/error (SkipDialog), worker message boxes, SSL, delete confirmation, "Open With" for unknown types | fixed | Finder's own KJobUiDelegate (AskUserActionInterface + OpenWithHandlerInterface): "An item named “X” already exists in this location." Replace / Keep Both / (Skip) / Stop + Apply to All; Merge for folder-onto-folder; "There is no application set to open the document “X”." Finder never links KIOWidgets, so KDE's delegate can't load | apps/finder/src/jobui.*, qml/JobAlert.qml |
| KIO password requests (kpasswdserver: KPasswordDialog for smb/sftp/webdav logins) | open | needs a Shelf `org.kde.kpasswdserver` replacement (AuthInfo marshalling + cache); local files never ask | — |
| KWallet / ksecretd unlock and "new wallet" prompts (also reached through the Secret portal, `Secret=kwallet`) | documented | ksecretd draws its own KPasswordDialog/KMessageBox; there is no external prompt hook. Fix: kwallet-pam (optdepend of shelf-session) + wallet password = login password: SDDM's PAM (already `-auth optional pam_kwallet5.so`) opens the wallet at login, so the prompt never appears | packaging/arch/shelf/PKGBUILD |
| Wi-Fi password (plasma-nm kded secret agent) | n/a | plasma-nm isn't installed or depended on; Shelf joins with nmcli and an inline password (Setup Assistant). A test fails if a Shelf package pulls plasma-nm in. A Control Center inline password field is future work | tools/tests/test_no_kde_ui.py |
| Bluetooth pairing (bluedevil kded agent, PIN dialogs) | n/a | bluedevil isn't installed or depended on; Shelf's Bluetooth is power + read-only paired list (bluetoothctl). Pairing UI (a BlueZ Agent1 in the shell) is future work | — |
| KWin "Window is not responding" kill dialog (kwin_killer_helper) | open | KWin runs the hard-coded `/usr/lib/kwin_killer_helper`; replacing it needs a KWin patch or overriding a kwin file. Activity Monitor's Force Quit is Shelf's | — |
| KScreen display-switch OSD (Meta+P / Display key, kscreen_osd_service) | off | `plasma-kscreen-osd.service.d/shelf.conf` skips it in Shelf sessions (macOS has no picker; Displays settings) | session/systemd/plasma-kscreen-osd.service.d/ |
| kded modules with KDE UI: donation message, Look-and-Feel auto switcher, free-space notifier | off | `/etc/xdg/shelf/kded6rc` | session/xdg/kded6rc |
| KWin title-bar right-click window menu | off | kwinrc `CommandActiveTitlebar3=Nothing` | session/xdg/kwinrc |
| Plasma shell / KRunner | off | drop-ins; Shelf's shell and Spotlight | session/systemd/ |
| "Settings" links: Jarvis "open settings" / "system preferences" | fixed | resolves to `org.shelf.settings`, never KDE's same-named systemsettings | agent/shelf_agent/system.py |
| Settings / Dock / Spotlight links into systemsettings, kcmshell, Discover | n/a | none found (grep of shell/, apps/, session/, portal/); App Store is Shelf's own | — |
| Terminal service (KDE "open terminal here") | fixed | `TerminalService=org.shelf.terminal.desktop` | session/xdg/kdeglobals-lnf |

## Fail-safes (never leave the owner without a working prompt)

- **polkit**: `shelf-polkit-agent.service` restarts on a crash (`Restart=on-failure`, `RestartMode=direct`); after 3
  failures in 60 s, a failed registration, or exit 3 (its dialog can't load: checked before registering and on every
  request) systemd starts `shelf-polkit-fallback.service` = KDE's agent. `tools/dev/failsafe-units.sh` proves the
  unit semantics on the running systemd (runtime-only throw-away units).
- **portal**: `kde-portals.conf` lists `shelf;kde` (KDE when shelf.portal isn't installed). At run time,
  `xdg-desktop-portal-shelf.service` has the same restart/OnFailure rules; its fallback `shelf-portal-relay` takes the
  backend's bus name and forwards every call unchanged to KDE's backend, so Open/Save keep working (KDE-styled)
  instead of failing. Test: `tools/tests/test_portal_relay.py`, e2e `PORTAL_BACKEND=relay tools/dev/portal-e2e.sh`.
- **logout prompt**: if the shell isn't running, nothing owns `org.kde.LogoutPrompt` and D-Bus activates KDE's
  ksmserver-logout-greeter as before.
- **Finder alerts**: a FileOps without the alert QML (tests, portal panels) answers every question with its cancel
  button instead of leaving the job waiting.

## Polkit and pam_faillock

Arch's `system-auth` counts an aborted PAM conversation as a failed login (3 in 15 min lock the account for 10 min).
The Shelf agent therefore starts the PAM session only when the user presses OK; Cancel/Esc, polkitd cancelling, or
the agent dying never leave a conversation behind. Tests with the real polkitd (`tools/dev/polkit-e2e.sh`) register
the agent for one throw-away process (`--process PID`, like pkttyagent) so the session's own agent is untouched, and
never type a password. If a test run ever records failures, `faillock --user $USER --reset` clears them (the user
owns `/run/faillock/$USER`).
