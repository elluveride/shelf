# "Jarvis" wake word: what it would take

Not built, and no package was added. This is for the owner to decide (IDEA.md 7.2 lists it as optional, off by default).
Today Jarvis listens only while Opt+Space is held, or between two taps of it.

## Packages
Engine: [openWakeWord](https://github.com/dscripka/openWakeWord) 0.6.0. It has a ready "hey jarvis" model. Just "Jarvis" would
need a model we train ourselves.

| Package | Where | Installed on this machine |
|---|---|---|
| python-openwakeword 0.6.0 | AUR, not reviewed | no |
| python-onnxruntime-cpu | extra | no |
| python-scipy, python-scikit-learn, python-requests, python-tqdm | extra | no |
| python-numpy | extra | yes |

- Together the packages from `extra` and what they pull in are a download of about 65 MB; the four large ones take about
  270 MB on disk.
- openWakeWord also asks for `tflite-runtime` on Linux. It can run on onnxruntime alone; whether the AUR package does that
  with Python 3.14 is not tested.
- The models are downloaded once from GitHub. The code is Apache 2.0, but the ready models are CC BY-NC-SA 4.0: fine for a private,
  non-commercial desktop, not for anything sold.
- `python-pyopen-wakeword` 1.1.0 (AUR) is a smaller alternative worth a look first. Not evaluated.

## CPU and battery
It has to run all the time: 16 kHz audio in 80 ms steps, so about 12 small model runs per second. The project says one core of a
Raspberry Pi 3 handles 15 to 20 models at once, so one model should be a small part of a core here. Not measured on this PC.
On a laptop, the microphone and that process staying awake would cost some battery.

## Privacy
- The microphone would be open the whole time the feature is on. That is the real cost.
- Detection runs on this computer. Until the wake word is heard, audio stays in a buffer of a few seconds in memory: never
  on disk, never sent.
- After the wake word it is the same as Opt+Space: whisper.cpp turns speech into text here, and only the text goes to Claude.
- Other people in the room are heard too, and it will sometimes wake by mistake. The project aims for fewer than one false wake
  in two hours, and misses under 5 %.

## What we would build
1. A separate small process started only when the switch in Settings > Jarvis > Voice is on (off by default), so that turning
   it off really closes the microphone.
2. A microphone indicator in the menu bar whenever it listens, with "Stop Listening" in its menu.
3. Off while the screen is locked. A spoken request still can't approve anything: confirmation sheets need a click.
4. On a hit it calls `StartListening`, which exists, and stops at a pause in speech, which doesn't exist yet (today the key release
   ends the recording).
5. Tests with recorded audio files, never the real microphone.

## Decision needed
- Is a microphone that is always open acceptable, and is "Hey Jarvis" fine instead of "Jarvis"?
- If yes: try it for a week, and measure CPU use and false wakes before it goes into a package.
