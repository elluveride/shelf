# Typing on the lock and login screens

Every printable key is typed once and in order, the first one too, on whichever display has the keyboard. The field shows
with it. Return, Escape, arrows, modifiers and media keys type nothing.

## How

- One `TextInput` (`themes/login/LoginScreen.qml`) has the keyboard from the first frame and is never disabled. Keys are not
  handed on from anywhere, so dead keys, AltGr and Shift work as in any field.
- A sent password leaves the field at once; dots stand in for it. What is typed during the check or the shake is the next try.
- `UnlockFlow.qml` decides when a password can be given to PAM. The check itself is PAM's and kscreenlocker's.

| Situation | Lock screen | Login screen |
|---|---|---|
| Return while the last password is checked | sent when the answer was no | waits: press Return again. SDDM drops a login that comes while its helper is still ending |
| Two passwords before PAM has asked once | the last one counts | as above |

## Keys that are not typed

- The key that ends the screen saver, and its repeats while it is held.
- The key that wakes displays that were off: KWin keeps it. The screen saver gives way to the lock screen 3 s after the
  displays went off, so it doesn't take a second key.
- Escape empties the field. kscreenlocker also turns the displays off when Escape goes up, so the next key wakes them.
- After Tab to Switch User, a dead key is lost (other characters go to the password).

## Traps

- The field has the keyboard while it is hidden; its own caret keeps the idle lock screen from redrawing twice a second.
- `authenticator.busy` is on between the first key and PAM's question, not during the check. A field disabled by it loses keys.
- kscreenlocker drops an answer that is given from inside `promptForSecretChanged`, without a word. Answer one turn later.
- PAM asks once. A display plugged in after that has not heard it; `UnlockFlow.qml` then starts a new conversation.
- Every display has its own lock screen, but there is one PAM conversation (`unlock/Answers.qml`).
- Qt (Wayland and X11) delivers a composed letter (é from a dead key) ahead of plain keys that arrived in the same batch. It
  happens with no time at all between keys, not at 15 ms a key.

## Tests

`tools/dev/saver.sh <out> <dark|light> typed silent masked retry endkey wake replug` (nested KWin, real greeter, own PAM),
`tools/dev/saver-dpms.sh` (displays that really turn off), `tools/dev/login-typing.py <theme-dir>` (real SDDM greeter, stand-in
daemon), and in ctest `tst_unlockflow.qml` and `tst_login_typing.qml`.
