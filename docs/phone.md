# Phone

What Apple's devices do together, between an Android phone and the desktop: `android/` is the app for the phone, `apps/phone/` the PC's side. Off until somebody
turns it on in the app Phone. Everything stays on the local network: no server, no account, no statistics.

**State (1 January 2027):** the protocol is version 2, and the app and the PC's side both speak it. The signed release build of the app was tried against the real service and its decoder in an emulator with
Android 16 (`tools/dev/android-real.py`). Focus and the PC's own players are only built on the phone's side: the service doesn't know them yet, and the app's Focus switch is greyed out and says so.

## What it does, next to Apple

"Emulator" means `tools/dev/android-e2e.py`: the real app in Android 16 against a PC made of Python (`fakepc.py`). "Service" means the release build against the real `shelf-phone-link`.
Nothing here was tested on the Galaxy S23, with a real mobile network, or over real Wi-Fi.

| Apple | Shelf | What Android refuses | Tested |
|---|---|---|---|
| Pairing with the same Apple account | QR code or six digits, no account | nothing | emulator (QR with its virtual camera), service (digits) |
| Battery of the iPhone on the Mac | battery and charging | nothing | emulator |
| iPhone notifications on the Mac | all but ongoing ones and apps switched off; reply, dismiss, gone on both | codes are blanked since Android 15 | emulator, service |
| Messages and text forwarding | conversations, sending, names from the contacts | RCS chats; codes come late on Android 17; group messages can't be sent, pictures are only counted | emulator with made-up texts, service |
| AirDrop | share sheet on the phone, files from the PC; asks first, goes on after a break | nothing | emulator and service, 60 MB |
| Universal Clipboard | PC to phone by itself; phone to PC with a button, the share sheet or a tile in Quick Settings. Text only, pictures go as files | reading the clipboard in the background | emulator, service |
| Handoff of web pages | share sheet to the PC; a page from the PC is offered as a notification | opening something from the background | emulator, service |
| Ping from the Watch, Find My | ring the phone, even when it is silent. Same network only, no map | nothing | emulator, service (no sound heard: the emulator has none) |
| Now Playing | the phone's players on the PC, with picture and controls. The PC's players on the phone: only the phone's half is built | nothing | service; the other way emulator |
| Calls on the Mac | who is calling, silence, decline, answer, hang up | the call's sound and dialling don't go through the app, see below | emulator with made-up calls; service: who is calling, and decline |
| iPhone Mirroring | screen and, with a switch of its own, touch and keyboard | showing the screen without a question each time, or while locked; passwords stay black | emulator; service: pictures, turning, Home |
| Continuity Camera | front or back camera as H.264 | starting it without a press on the phone | emulator, 30 pictures a second from its virtual camera; service |
| Scan documents | pages, corners by hand if needed, PDF to the PC | as the camera | emulator, two pages; service, one |
| Focus on all devices | Do Not Disturb the same on both: the phone's half. **Not on the PC yet**, so the switch is greyed out | different Focus modes: only on and off | emulator, with the made-up PC only |
| Instant Hotspot, unlocking, Sidecar, AirPlay | not built, see below | | |

What one picture of the emulator can't say: how smooth the glass is on the S23. There it took 350 ms for a page with glass and 129 ms without, all drawn by the processor.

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
| Another program on the PC | texts, files and the rest are only answered to Shelf's own apps: the caller must hold the app's name on the bus and run the very program file installed next to the service. Taking a free name is not enough. That doesn't stop malware that gets into one of these apps (`LD_PRELOAD`, say), which runs as the same user and can read the screen as well; nor one that starts Shelf's program itself and keeps the connection, or that listens to the whole session bus (`busctl --user monitor`), where texts, notifications and the pairing code pass |
| Somebody with the PC's disk | texts are never written to it. The key, the phone's name and hash are in `~/.local/share/shelf/phone`, readable by the user only |
| Logs | say that something happened, never who or what |

Left over: anybody in the network can see that the port is open, and that two devices talk.

## What Android doesn't give

Shown in the app where it matters; the list of conversations is never called complete.

- **RCS chats** (Google Messages): there is no interface for other apps. Google Messages keeps copies of some of them among the MMS, so a part may
  appear. Since Android 17 [encrypted ones are hidden](https://developer.android.com/about/versions/17/summary) from other apps. New ones still come as notifications and can be answered there.
- **What Shelf sent itself** is hidden from it on Android 17 too (KDE's report above). The app therefore keeps its own list of what it sent,
  the newest 200, encrypted with a key (AES-GCM) that can't leave Android's keystore. Not keeping them would leave holes in every conversation on Android 17. Unpairing deletes list and key; the app takes part in no backup.
- **One-time codes** come [up to three hours late](https://developer.android.com/about/versions/17/behavior-changes-all) on Android 17, and since [Android 15](https://developer.android.com/about/versions/15/behavior-changes-all) they are blanked in notifications.
  Apps for watches and other companion devices are exempt; pretending to be one isn't done here.
- **Group messages (MMS)** can be read, not sent. Pictures are only counted.
- Notification and accessibility access are [restricted settings](https://support.google.com/android/answer/12623953): for an app from a file they have to be allowed first, in the app's page in Android's settings.

## Installing the app on one's own phone

With a cable, on a Galaxy S23. Written from the documentation and not tried on a real phone yet.

1. **Developer options:** Settings > About phone > Software information, press "Build number" seven times. Then Settings > Developer options > USB debugging: on.
2. **Auto Blocker:** Settings > Security and privacy > Auto Blocker: off while installing. Samsung turns it on by default, and it [blocks commands over the cable](https://www.samsung.com/uk/support/mobile-devices/protect-your-galaxy-device-with-the-new-auto-blocker-feature/).
3. **Cable** in, and allow this PC on the phone.
4. **On the PC**, with the adb of any Android SDK (`~/Android/Sdk/platform-tools/adb`):

   ```
   adb devices                          # one line that ends in "device"
   adb -d install -r shelf-phone.apk
   ```

5. **Afterwards** USB debugging off and Auto Blocker on again. Shelf doesn't need the cable.
6. **Pair:** on the PC open Phone, turn it on and press "Pair a phone"; on the phone open Shelf and scan the code. Both in the same Wi-Fi; a guest network usually keeps devices apart. **Firewall:** if ufw or firewalld is on, the
   page with the code says so and shows the command for the own network, such as `sudo ufw allow from 192.168.1.0/24 to any port 47321 proto tcp`. Only root can read the rules, so the page can't know
   whether they let the phone in already. Without the rule the phone's packets vanish and its app says "The computer doesn't answer". To undo: the same command with `delete allow`.
7. **Turn on what is wanted** under Features. Each switch says why it needs a permission. If Android greys out notification or accessibility access ("Restricted setting"):
   Settings > Apps > Shelf > ⋮ > Allow restricted settings, then again.
8. **Battery:** Settings > Battery > Background usage limits > Never sleeping apps: add Shelf.
   **VPN on the phone:** most forbid apps to go around them (EPERM). Shelf then takes the way through the VPN, which leads to the PC when the VPN
   allows local devices, and otherwise says that the VPN is the reason: allow the local network there, or leave Shelf out (split tunneling).
   Tried in the emulator with a VPN of each kind (`tools/dev/android-vpn.py`), not with a real provider's app.

Updates go the same way with `-r`; the pairing stays. **A debug build that is already on the phone can't be updated by this one**, because it is signed with another key: unpair, remove it
(`adb -d uninstall org.shelf.phone`), install the release, pair again. To build: `android/release.sh OUT.apk` with JDK 17 and `ANDROID_HOME`. The release isn't debuggable and is made small by R8 (4 MB instead of 32).
Its key and password are made the first time in `~/.local/share/shelf-dev-keys` (only the user can read it), never in the source tree and never given to Gradle. **Keep a copy of that folder**: without the key no update is possible. `:stage` is a made-up app for the tests and doesn't belong on a real phone.

**`adb install` over a cable is the simplest way.** Google's [verification of developers](https://developer.android.com/developer-verification/guides/faq) leaves it alone: no registration, no waiting. Without a
cable, a file from an unregistered developer needs a one-time setup with a restart and 24 hours of waiting. A free account for
up to 50 devices exists as well, but it means registering with Google.

Samsung puts apps to sleep that aren't opened for a while ([its rules](https://developer.samsung.com/mobile/app-management.html)). A foreground service of an app made for
Android 14 or later is said to be left alone since One UI 6; adding Shelf to "Never sleeping apps" makes sure. The service has the type
`connectedDevice`, which has no time limit, unlike `dataSync` with its six hours a day.

The app is made for Android 16 (API 36) and runs from Android 13 (API 33), with which the Galaxy S23 came. Aiming at 37 would delay all one-time codes and needs one more
permission for the local network; that is for later.

## Looked into, not built

- **The sound of a call on the PC** can't come through the app: Android gives a call's sound to no app that isn't part of the system. It goes over Bluetooth, with the PC as the phone's hands-free
  set. PipeWire has that built in (role `hfp_hf`) and offers the calls on D-Bus as `org.pipewire.Telephony`, with Answer and Hangup; the library on this PC (PipeWire 1.6.12) contains both. Needed are a
  Bluetooth adapter, pairing the phone with the PC and the role turned on in WirePlumber. Not tried: no phone, no call, no sound. It would also work without the app, and for an iPhone.
- **Unlocking the PC with the phone** is the owner's decision. Possible: the phone signs a random number from the PC with a key in its keystore that only opens after a fingerprint. The danger is distance:
  Wi-Fi doesn't say how far away the phone is, so it must be a press on the phone each time, never mere nearness. PAM and the lock screen would have to ask the service, and the password must always stay possible.
- **Turning on the hotspot:** Android 16 has made [`TetheringManager.startTethering`](https://developer.android.com/reference/android/net/TetheringManager) public, but its page doesn't say which permission an ordinary app needs. Not tried.
  Certain is only that Shelf could open the hotspot's page in the settings, and the PC could join a network it already knows.
- **Root and Shizuku** would allow reading the clipboard in the background and the screen without a question. Not used: they open the phone to far more than that.

## The screen: how and why

- **Phone:** MediaProjection into a Surface, MediaCodec makes H.264 (baseline, no B-frames, 30 frames a second, 1.5 to 8 Mbit/s by size, a key frame when asked), sent as frames of kind 2 over the
  same connection. Android asks [before every session](https://developer.android.com/media/grow/media-projection), shows it in the status bar and ends it when the phone is locked. So the desktop can ask for
  the screen, but somebody has to allow it on the phone each time. Codes and passwords stay black. It needs a service of the type `mediaProjection`.
- **PC:** decoding in software. H.264 on recent NVIDIA cards has no decoder in the open driver ([table](https://nouveau.freedesktop.org/VideoAcceleration.html)), and it isn't needed: see the measurement below.
  libavcodec runs in a process of its own without network or files, because decoders are the part that breaks on hostile input; it hands finished pictures to Phone through shared memory.
- **Falling behind:** the PC says how many frames it has shown. More than three on the way, and the phone drops frames up to the next key frame, so that texts never wait behind video.
- **Measured:** ffmpeg decodes made-up H.264 of 1080 × 2340 at 6 Mbit/s with 365 frames a second on one thread of a Ryzen 5 4500 while other builds ran, so 30 frames a second
  take about 8 % of one core. A real phone's stream and the time from finger to picture were not measured.
- **Control** needs an accessibility service, which can press anything on the phone. So: off, with a switch of its own on the phone,
  and it does something only while the screen is shown.
