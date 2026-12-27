# Accents in other people's apps: an input method (prototype, off)

`tools/input-method` is a Wayland input method (zwp_input_method_v1) for KWin that shows Shelf's accent popover in apps that don't
use ShelfKit. **It is not built by default, never installed and nothing starts it** (`tools/tests/test_input_method_off.py`): while
it runs every key of every text field goes through it, so a fault in it can stop all typing.

Try it in a nested KWin only:

    cmake -B build -DSHELF_BUILD_INPUT_METHOD=ON … && ninja -C build
    python3 tools/dev/input-method-e2e.py outer build <folder for the results>

## How it works

KWin starts the program named by kwinrc `[Wayland] InputMethod` and gives it a connection of its own. With a text field focused it
takes the keyboard and passes each key on at once. A letter with accents held for 350 ms (or 60 ms less than the repeat delay, if
that is shorter): the app is told the key went up, so that it stops repeating, and the popover shows. The choice replaces the letter
through delete_surrounding_text and commit_string.

## What works (nested KWin 6.8.4, 26 December 2026)

| | |
|---|---|
| GTK 3 entry | held e, 2: é |
| Plain Qt Quick field | arrows and Return; Escape keeps the letter; x repeats |
| Password field | repeats, no popover |
| Konsole | repeats, no popover |

## What doesn't

- **The popover is in the wrong place.** KWin puts an input method's panel below the caret, with the tail pointing away from the
  letter; under GTK 3 it was about 110 px too low and outside the window. The protocol has no say in it.
- 350 ms is a fixed figure because GTK 3 starts repeating after 500 ms whatever KWin says, so the setting isn't followed.
- Light or dark and the accent colour aren't read from the settings.
- Not tried: Firefox/Zen, Chromium and Electron, GTK 4, XWayland apps (they have no Wayland text input), other layouts than US,
  dead keys, games, fractional scale, the lock screen. An input method for Chinese or Japanese could not run beside it: KWin
  takes one.

## Latency

60 keys, from the fake key press to the changed text in a GTK 3 entry, on a PC doing other work:

| | median | 95 % |
|---|---|---|
| without | 0.56 ms | 3.27 ms |
| with | 0.76 ms | 2.84 ms |

So about 0.2 ms more per key. Inside the program a key takes 0.015 ms (median of 240); the slowest, 33 ms, are the arrow keys that
draw the popover again.

## When it fails

- **Crash:** a key typed 0.3 s later arrived in the app, KWin had started the program again, and accents worked again without
  focusing the field anew. A key pressed at the very moment of the crash was not tested.
- **Crash after crash:** KWin gave up after the fifth start ("Input Method keeps crashing, please fix") and typing went on without it.
- **Hang (stopped with SIGSTOP):** **no key reaches the text field** until it goes on; then the key arrived. KWin has no
  time limit, so a real hang blocks typing until the program is killed, from another machine or a console.

## Before it could be switched on

A watchdog that ends it when it stops answering, the place of the popover (KWin's side, in Shelf's own plugin), the untested apps
above, and a way to turn it off that needs no keyboard.
