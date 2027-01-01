# Phone

What Apple's devices do together, between an Android phone and the desktop: `android/` is the app for the phone, `apps/phone/` the PC's side. Off until somebody
turns it on in the app Phone. Everything stays on the local network: no server, no account, no statistics.

**State (31 December 2026):** the protocol is version 2. The PC's side so far is only the code for the line itself (`apps/phone/src`), for version 1. The Android app is being
written; an earlier version of this page said it existed, which was wrong: nothing of it was ever saved.

## Not KDE Connect's protocol

It would bring a tested app and other people's devices. But the phone needs an app of Shelf's own anyway, and then compatibility buys little:
its protocol announces every device by broadcast to the whole network, carries much that isn't wanted here (running commands, typing), and
shares the same gaps, because Android sets them ([RCS](https://bugs.kde.org/show_bug.cgi?id=464654), [Android 17](https://bugs.kde.org/show_bug.cgi?id=523424)).
A small protocol with one schema and limits on every field is easier to check. KDE Connect can run beside it; nothing here uses its ports.

## Protocol

- **Who calls whom:** the PC listens on TCP 47321, only on private IPv4 addresses of its own network cards, and only while Phone is on. The phone
  connects, because it is the one that moves about. Calls from outside the card's own subnet are dropped.
- **TLS 1.3 only.** Both sides have a self-made certificate (P-256) whose private key never leaves the device; on the phone it lies in Android's
  keystore. After pairing each side knows the SHA-256 of the other's certificate and talks to nobody else. No resumed sessions.
- **Frames:** four bytes length, one byte kind (1 = JSON, 2 = video, 3 = a piece of a file), the rest. JSON objects have their name in `t`. All numbers are big-endian.
- **One schema:** [apps/phone/protocol.json](../apps/phone/protocol.json) names every message, every field and its longest value; both sides and the
  tests read this file. A field that is too long or of the wrong kind ends the connection. Unknown messages are ignored, so versions can differ.
- **Limits:** 2 KiB a frame until the phone is known, 512 KiB afterwards; 20 messages a second with a reserve of 200; four strangers at a time,
  ten seconds each.
- **Requests** carry a number `re`, and the answer has the same. Nothing is repeated by itself. A text to send has an id as well, and the phone
  sends each id once.

- **What a side can do** (`state` with `can`; the words are listed under `can` in the schema): said right after `hello`, and again whenever a permission or a switch changes.
  Nobody asks for something the other hasn't named. So an iPhone app can leave out what iOS doesn't allow, and nothing else changes.
- **Order on the line:** messages first, then pictures of the screen, then files. Files and pictures travel in pieces of at most 32 KiB and only a little of them is on the way
  at a time, so a text waits for one piece at the most, never for a file.

- **Confirmations** and strokes (`file.got`, `video.shown`, `input.stroke`, under `acks` in the schema) come as fast as the data goes, so they don't count as messages; their own limit is 600 a second with a reserve of 1200.
  Frames of kind 2 and 3 aren't messages either: files are held by the window, pictures by `videoBehind` and `videoPerSecond`.

### Files

Both directions work the same. The sender makes a number for each offer; the phone's are even, the PC's odd.

1. `file.offer` names up to 100 files with their sizes. **The receiver asks its person first**; not one byte comes before that. Four offers may wait, each for two minutes.
   The exception is `"for": "scan"`: the PC asked for it itself (`scan.start`, not more than ten minutes ago).
2. Yes is `file.answer` with the place to begin (file 0, byte 0), no is `file.stop` with `declined`.
3. The data comes in frames of kind 3: offer (4 bytes), file (2), place in the file (8), up to 32 KiB. Every piece must begin exactly where the last one ended and stay within the promised
   size; anything else ends the connection.
4. The receiver says with `file.got` how much it has written, every 256 KiB. The sender keeps at most 1 MiB ahead of that.
5. `file.end` carries the SHA-256 of the file. Only when it fits, the file gets its name, and the receiver confirms with a `file.got` of the whole size. That one is never said earlier.
   Otherwise `file.stop` with `broken`. An empty file is only a `file.end`.
6. **Stopping:** either side says `file.stop` at any time, and the receiver deletes what isn't whole. Pieces still on the way are dropped, up to 1 MiB of them.
7. **Broken connection:** both keep a transfer for ten minutes. After `hello` the sender says `file.resume`, and the receiver answers with `file.answer` and the place where it goes on, with the last
   `file.got` if everything had arrived, or with `file.stop` and `unknown`. If the file has changed meanwhile, the sender stops with `changed`.

Names come from the other side and are hostile: `safe_name` in `tools/dev/fakephone.py` is the rule (one name without folders, not hidden, no control or direction characters, 200 bytes), and
`vectors.json` has the cases. An existing file is never replaced, and nothing received opens by itself.

### Screen and camera

`video.start` (from the PC) names what it wants, the longest side and the pictures a second. The phone may offer it first (`video.offer`), but the PC still has to ask. `video.on` says the real size, and again
when the phone is turned. The pictures are H.264 with start codes, in frames of kind 2: video (4 bytes), picture (4), flags (1: key picture, 2: the decoder's settings, 4: last piece of this picture),
time in ms (4), up to 32 KiB. The PC confirms each picture it has shown (`video.shown`); with more than three on the way the phone leaves pictures out until the next key picture.
`input.*` counts only while the screen with this number is shown, and only if the phone has named `screen.control`. Places are fractions of the picture: 0 to 65535 on both axes.
`input.stroke` is a finger: points with their time in ms since it went down, in parts of up to 64 while it moves (every 50 ms is enough), with the same `stroke` number until `last`.
`input.text` is typed text; in it `\b` takes away the character before, or the selection, and `\n` is Return. `turn` in `video.on` says how many quarter turns clockwise put the picture upright
(the screen always comes upright, a camera lies on its side).

### The smaller things

- **`clip`** is a text that was copied; it goes onto the other's clipboard and is never sent back. What is marked as a password is never sent. Pictures go as files.
- **`page`** is offered, never opened by itself. Only `http` and `https` without a name or password in the address (`good_page`, cases in `vectors.json`).
- **`media`** is what plays; numbers in ms. `at` was right when the message was sent. Each side names its own players, and `media.do` is about the other's.
- **`call`** is said when the phone rings, when the call is taken, and when it is over. `call.do` may only ask for what `can` of this call lists.
- **`focus`** is said only when somebody changes it on that side, never as an echo of the other.
- **`ring`** makes the phone ring even when it is silent, until `ring` with `on: false` or a press on the phone; the phone answers with `ringing`, also when it stops.

### Pairing

One phone at a time. The PC accepts pairing for two minutes after a press on its screen, and five wrong tries end it.

- **QR code:** port, the PC's certificate hash, a random 128-bit secret and the PC's addresses. The phone checks the certificate while it connects,
  before it says anything, then proves that it saw the secret: `HMAC(secret, "shelf-phone-1" "phone" pcHash phoneHash)`. The PC proves the same with `"pc"`.
  The secret works once. The code is no web link, so no other app can open it, and only private addresses in it are accepted.
- **Comparing six digits**, when there is no camera: the PC first commits to a random number (`SHA-256`), the phone sends its own, then the PC
  reveals its number. Both show six digits made of the two numbers and the two hashes, and a person confirms on both sides. Because of the commitment
  somebody in the middle has one guess in a million, not as many as a computer can make.

### Finding each other again

The PC's addresses come with the QR code and with every connection. If Avahi runs, the PC also announces `_shelf-phone._tcp` with the first
eight bytes of its certificate hash; Shelf doesn't start Avahi. When the address has changed and there is no Avahi, scan a new code: the pairing stays.

### Unpairing

On either side. The other hears it at once if it is connected, both forget the hash, and the PC forgets everything it had from the phone. If it was
not connected, the PC refuses at the next attempt (`not-paired`), and the phone then forgets as well.

## Threats

| Who | What stops them |
|---|---|
| Somebody in the same network, listening or in the middle | TLS 1.3, both certificates pinned, pairing bound to both |
| A replayed or photographed QR code | the secret works once and for two minutes; the PC then shows the name of the phone that is paired |
| A stranger's device, a second phone | gets `not-paired` or `busy`, never a name or a text; connections, time and size are limited |
| A paired phone gone bad, or its app | the schema; texts are shown as plain text; pictures are PNG only, small, decoded in the service and written anew; it can't start, read or type anything on the PC |
| Another program on the PC | sending is only accepted from the app Phone, or as a reply typed into a notification. That stops accidents and scripts, not malware running as the same user, which can read the screen as well |
| Somebody with the PC's disk | texts are never written to it. The key, the phone's name and hash are in `~/.local/share/shelf/phone`, readable by the user only |
| Logs | say that something happened, never who or what |

Left over: anybody in the network can see that the port is open, and that two devices talk.

## What Android doesn't give

Shown in the app where it matters; the list of conversations is never called complete.

- **RCS chats** (Google Messages): there is no interface for other apps. Google Messages keeps copies of some of them among the MMS, so a part may
  appear. Since Android 17 [encrypted ones are hidden](https://developer.android.com/about/versions/17/summary) from other apps. New ones still come as notifications and can be answered there.
- **What Shelf sent itself** is hidden from it on Android 17 too (KDE's report above). The app therefore keeps its own list of what it sent.
- **One-time codes** come [up to three hours late](https://developer.android.com/about/versions/17/behavior-changes-all) on Android 17, and since [Android 15](https://developer.android.com/about/versions/15/behavior-changes-all) they are blanked in notifications.
  Watches are exempt; pretending to be one isn't done here.
- **Group messages (MMS)** can be read, not sent. Pictures are only counted.
- Notification and accessibility access are [restricted settings](https://support.google.com/android/answer/12623953): for an app from a file they have to be allowed first, in the app's page in Android's settings.

## Installing the app on one's own phone

**`adb install` over a cable is the simplest way.** Google's [verification of developers](https://developer.android.com/developer-verification/guides/faq) leaves it alone: no registration, no waiting. Without a
cable, a file from an unregistered developer needs a one-time setup with a restart and 24 hours of waiting. A free account for
up to 50 devices exists as well, but it means registering with Google.

Samsung puts apps to sleep that aren't opened for a while ([its rules](https://developer.samsung.com/mobile/app-management.html)). A foreground service of an app made for
Android 14 or later is said to be left alone since One UI 6; adding Shelf to "Never sleeping apps" makes sure. The service has the type
`connectedDevice`, which has no time limit, unlike `dataSync` with its six hours a day.

The app is made for Android 16 (API 36) and runs from Android 13 (API 33), with which the Galaxy S23 came. Aiming at 37 would delay all one-time codes and needs one more
permission for the local network; that is for later.

## The screen (a design, not built)

- **Phone:** MediaProjection into a Surface, MediaCodec makes H.264 (baseline, no B-frames, 30 frames a second, 6 Mbit/s, a key frame when asked), sent as frames of kind 2 over the
  same connection. Android asks [before every session](https://developer.android.com/media/grow/media-projection), shows it in the status bar and ends it when the phone is locked. So the desktop can ask for
  the screen, but somebody has to allow it on the phone each time. Codes and passwords stay black. It needs a service of the type `mediaProjection`.
- **PC:** decoding in software. H.264 on recent NVIDIA cards has no decoder in the open driver ([table](https://nouveau.freedesktop.org/VideoAcceleration.html)), and it isn't needed: see the measurement below.
  libavcodec runs in a process of its own without network or files, because decoders are the part that breaks on hostile input; it hands finished pictures to Phone through shared memory.
- **Falling behind:** the PC says how many frames it has shown. More than three on the way, and the phone drops frames up to the next key frame, so that texts never wait behind video.
- **Measured:** ffmpeg decodes made-up H.264 of 1080 × 2340 at 6 Mbit/s with 365 frames a second on one thread of a Ryzen 5 4500 while other builds ran, so 30 frames a second
  take about 8 % of one core. A real phone's stream and the time from finger to picture were not measured.
- **Control** is a later step of its own: it needs an accessibility service, which can press anything on the phone. So: off, with a switch of its own on the phone,
  only while the screen is shown, and never kept on by itself.
