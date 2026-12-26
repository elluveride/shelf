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
| KIO password requests (kpasswdserver: KPasswordDialog for smb/sftp/webdav logins) | fixed | shelf-net-agent owns `org.kde.kpasswdserver6`: "Enter your name and password for the server “X”.", "Remember this password in my keychain" (org.freedesktop.secrets, only when it is running and unlocked) | apps/net-agent/src/passwdserver.*, secretstore.* |
| KWallet / ksecretd unlock and "new wallet" prompts (also reached through the Secret portal, `Secret=kwallet`) | open, KDE's window stays | no clean way to replace it; kwallet-pam keeps it from appearing. See "The KWallet prompt" below | tools/dev/kwallet-pam.py, packaging/arch/shelf/PKGBUILD |
| Wi-Fi / 802.1X / VPN password (plasma-nm kded secret agent) | fixed | Control Center's Wi-Fi detail joins new networks with an inline password (NetworkManager D-Bus; a refused password is asked again and its profile removed); shelf-net-agent is the NM secret agent for everything NM itself asks (saved network with a stale password, VPN). plasma-nm isn't installed; a test fails if a Shelf package pulls it in. Settings > Wi-Fi joins (new 802.1X networks too: PEAP/TTLS with MSCHAPv2, the server certificate is checked only when a server name is given), forgets and shows details. Not covered: networks that need client certificates, hidden networks, changing Auto-Join | shell/backend/wifijoin.*, apps/settings/src/wifi.*, shell/controlcenter/WifiPasswordForm.qml, apps/net-agent/src/nmsecretagent.* |
| Bluetooth pairing (bluedevil kded agent, PIN dialogs) | fixed | Settings > Bluetooth (Connect / Disconnect / Forget, Nearby Devices) over BlueZ D-Bus; shelf-net-agent is the default `org.bluez.Agent1`: "Is this code shown on “X”?", PIN entry, code to type, service authorisation. bluedevil isn't installed | shell/backend/bluetooth.*, apps/settings/qml/panes/BluetoothPane.qml, apps/net-agent/src/bluezagent.* |
| KWin "Window is not responding" kill dialog (kwin_killer_helper) | replaced | KWin looks for `kwin_killer_helper` next to its own binary before `/usr/lib` (killprompt.cpp): `/usr/bin/kwin_killer_helper` (apps/not-responding) shows Shelf's alert in Shelf sessions and hands over to KDE's helper in others, for remote X clients and when the alert can't load. No KWin file is changed | tools/dev/not-responding.py: the nested KWin starts it, takes it back, Force Quit works |
| Login splash (ksplashqml) | off | `plasma-ksplash.service.d/shelf.conf` skips it in Shelf sessions: black, then the desktop | session/systemd/plasma-ksplash.service.d/ |
| KScreen display-switch OSD (Meta+P / Display key, kscreen_osd_service) | off | `plasma-kscreen-osd.service.d/shelf.conf` skips it in Shelf sessions (macOS has no picker; Displays settings) | session/systemd/plasma-kscreen-osd.service.d/ |
| kded modules with KDE UI: donation message, Look-and-Feel auto switcher, free-space notifier | off | `/etc/xdg/shelf/kded6rc` | session/xdg/kded6rc |
| KWin title-bar right-click window menu | off | kwinrc `CommandActiveTitlebar3=Nothing` | session/xdg/kwinrc |
| Plasma shell / KRunner | off | drop-ins; Shelf's shell and Spotlight | session/systemd/ |
| "Settings" links: Jarvis "open settings" / "system preferences" | fixed | resolves to `org.shelf.settings`, never KDE's same-named systemsettings | agent/shelf_agent/system.py |
| Settings / Dock / Spotlight links into systemsettings, kcmshell, Discover | n/a | none found (grep of shell/, apps/, session/, portal/); App Store is Shelf's own | — |
| Terminal service (KDE "open terminal here") | fixed | `TerminalService=org.shelf.terminal.desktop` | session/xdg/kdeglobals-lnf |

## The KWallet prompt

**How it is shown.** `ksecretd` (package kwallet 6.32) owns the wallet and org.freedesktop.secrets. When an app saves or
asks for a secret and the wallet is closed, ksecretd itself builds the window: KDE's password dialog, the "new wallet"
assistant, or a message box (ksecretd.cpp, knewwalletdialog.cpp). They are compiled in: there is no helper program,
D-Bus agent or plugin that could be swapped, as there is for polkit, the portals or KWin's kill dialog.

**Why Shelf has no prompt of its own.** The ways left are all worse than the window:

- patch or replace ksecretd: a fork of the program that holds every saved password, to be updated with each KDE release;
- ask in a Shelf window and pass the password on: the only door ksecretd has is the one made for PAM (a hash derived from
  the password, handed over at start). Shelf would read and handle the wallet password itself, and would have to restart
  ksecretd to use it;
- another secret service (gnome-keyring): it has its own GTK prompt, and the passwords saved so far would have to move.

**What kwallet-pam does.** SDDM's PAM files already call `pam_kwallet5.so` as optional; the package only adds the module.
At login it derives the wallet's key from the typed password and hands it to ksecretd, so the wallet is open before any
app asks. `tools/dev/kwallet-pam.py` plays PAM's part with a made-up password, a throwaway home and a private bus:

- without it, the first app that saves a password brings up KDE's window;
- with it, saving works with no window, and after the next login the secret is there, again with no window;
- if the wallet's password isn't the login password (an older wallet, or the login password was changed later), KDE's
  window comes back.

**For the owner:** `kwallet-pam` is not installed. Installing it is his decision, as it is part of the login; it stays an
optional dependency. An existing wallet needs the login password as its password (KWalletManager > Change Password). It
needs a login with the password: autologin has none to pass on. Not tried on his real login.

## Fail-safes (never leave the owner without a working prompt)

- **polkit**: `shelf-polkit-agent.service` restarts on a crash (`Restart=on-failure`, `RestartMode=direct`); after 3
  failures in 60 s, a failed registration, or exit 3 (its dialog can't load: checked before registering and on every
  request) systemd starts `shelf-polkit-fallback.service` = KDE's agent. `tools/dev/failsafe-units.sh` proves the
  unit semantics on the running systemd (runtime-only throw-away units).
- **portal**: `kde-portals.conf` lists `shelf;kde` (KDE when shelf.portal isn't installed). At run time,
  `xdg-desktop-portal-shelf.service` has the same restart/OnFailure rules; its fallback `shelf-portal-relay` takes the
  backend's bus name and forwards every call unchanged to KDE's backend, so Open/Save keep working (KDE-styled)
  instead of failing. Test: `tools/tests/test_portal_relay.py`, e2e `PORTAL_BACKEND=relay tools/dev/portal-e2e.sh`.
- **network prompts**: `shelf-net-agent.service` restarts on a crash and needs no fallback unit: once it is gone,
  `org.kde.kpasswdserver6` is unowned and D-Bus activates KDE's kiod6 for the next server login (it never ships an
  activation file for that name). It checks that its alert loads before registering anything (exit 3 otherwise). If
  kiod6 already owns the name, it queues behind it. Without it NetworkManager has no agent (Control Center still joins
  new networks) and BlueZ refuses pairings that need a code.
- **logout prompt**: if the shell isn't running, nothing owns `org.kde.LogoutPrompt` and D-Bus activates KDE's
  ksmserver-logout-greeter as before.
- **Finder alerts**: a FileOps without the alert QML (tests, portal panels) answers every question with its cancel
  button instead of leaving the job waiting.

## Testing the network prompts

Only against the mocks in `tools/dev/netmock` (mock NetworkManager, bluetoothd and Secret Service on private buses;
`private-system-bus.sh` sets `DBUS_SYSTEM_BUS_ADDRESS`, and mocks and tests refuse to run on the real bus): CTest
`shell-netmock` and `net-agent-mocks`; screenshots with `tools/dev/netmock/shots.sh`. `shelf-net-agent --demo <kind>`
shows one alert without any bus. `tools/dev/netmock/kpasswd-failsafe.sh <build>` proves the kiod6 fallback on a private
session bus.

## Polkit and pam_faillock

Arch's `system-auth` counts an aborted PAM conversation as a failed login (3 in 15 min lock the account for 10 min).
The Shelf agent therefore starts the PAM session only when the user presses OK; Cancel/Esc, polkitd cancelling, or
the agent dying never leave a conversation behind. Tests with the real polkitd (`tools/dev/polkit-e2e.sh`) register
the agent for one throw-away process (`--process PID`, like pkttyagent) so the session's own agent is untouched, and
never type a password. If a test run ever records failures, `faillock --user $USER --reset` clears them (the user
owns `/run/faillock/$USER`).
