# Wallpaper screen saver

Settings > Wallpaper > Screen Saver…, off by default. After the idle time the desktop fades into its own wallpaper, which
then drifts slowly behind the large clock on every display. Any key or movement ends it.

## Why it is part of the lock screen

A screen saver as a window of its own would cover an unlocked desktop, and would have to hand over to the lock at the right
moment. Shelf has no such window. The saver is a picture that kscreenlocker's own greeter draws over the password screen
(`themes/lockscreen/.../saver/`), so the real lock is running before the first pixel of it is there.

| Setting | Who does it | What happens |
|---|---|---|
| Start when inactive | kscreenlocker, `Timeout` | locks; the greeter shows the saver |
| Require password after… | kscreenlocker, `LockGrace` | until then KWin takes the lock away at the first key or movement; after that they end the saver and the password screen is there |
| Never | kscreenlocker, `RequirePassword` | KWin always takes the lock away |

Shelf changed nothing about these times or about who asks for the password. What keeps the saver away (video, calls, games)
is also kscreenlocker's: `org.freedesktop.ScreenSaver.Inhibit`, PowerDevil's inhibitions, Wayland idle inhibitors.

## When something goes wrong

- The saver is off: `LockScreen.qml` reads that one setting and loads nothing.
- Its QML doesn't load, throws, or the wallpaper is missing: the password screen underneath is what you see.
- Its fade never ends: `LockScreen.qml` unloads it 0.6 s after the first key or movement.
- The greeter crashes: the session stays locked, kscreenlocker starts another greeter with software rendering, and under
  software rendering the saver never starts.

## Pieces

- `saver/SaverPicture.qml`: wallpaper, drift, clock. Also the preview in Settings. Each step waits for the frame before it, at
  least 34 ms, so it stops by itself when the displays are off. After 3 s without a frame the saver ends, and the displays
  come back with the lock screen.
- `saver/LockSaver.qml`: settings, input, fades. `SaverState.qml`: ends it on all displays together.
- `kwin/effects/glass/saverfade.cpp`: keeps the desktop's last picture on the screens until the greeter is up and fades it
  out. Only during the grace time; with "Immediately", Lock Screen and sleep the desktop is never drawn after the lock.
- Hot corner and Spotlight, "Start Screen Saver": the shell leaves a note in `$XDG_RUNTIME_DIR/shelf-lock/saver.ini` and calls
  Lock. kscreenlocker has no way to be asked for a lock with a grace time, so this needs the password at once (unless it is
  set to Never). macOS would wait for the grace time here.

The key that ends the saver is not typed into the password, the next one is: docs/lock-screen-typing.md.

## Tests

`tools/dev/saver.sh <out> <dark|light> [case...]` runs real locks of a nested KWin with the real greeter, a private system bus
and a PAM stack of its own (password "test"). Never test this in the live session.

Turned-off displays need `tools/dev/saver-dpms.sh` (KWin's virtual displays never turn off), the Settings pane has
`tools/dev/saver-settings.py`. nouveau tells no process its graphics memory; watch the card's total beside `run:200`.

Measured in the nested session on the owner's PC: about 26 redraws a second; one 1440x900 display 4 % of a core in the greeter
and 2 % in KWin, two displays 8 % and 7 % beside other builds; displays off 0 redraws, 0.05 %. The greeter took 73 MB of its
own memory with the saver and 70 MB without. 200 starts and stops: KWin +0.4 MB, shell +1.0 MB.
