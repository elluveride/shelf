# Phone

Texts and notifications of an Android phone on the desktop: `android/` is the app for the phone, `apps/phone/` the PC's side. Off until somebody
turns it on in the app Phone. Everything stays on the local network: no server, no account, no statistics.

**State:** the PC's side works against a phone made of Python (`tools/dev/fakephone.py`). The Android app is written but **was never compiled and
never ran on a phone**. The phone's screen is only designed (last section).

## Not KDE Connect's protocol

It would bring a tested app and other people's devices. But the phone needs an app of Shelf's own anyway, and then compatibility buys little:
its protocol announces every device by broadcast to the whole network, carries much that isn't wanted here (running commands, typing, files), and
shares the same gaps, because Android sets them ([RCS](https://bugs.kde.org/show_bug.cgi?id=464654), [Android 17](https://bugs.kde.org/show_bug.cgi?id=523424)).
A small protocol with one schema and limits on every field is easier to check. KDE Connect can run beside it; nothing here uses its ports.

## Protocol

- **Who calls whom:** the PC listens on TCP 47321, only on private IPv4 addresses of its own network cards, and only while Phone is on. The phone
  connects, because it is the one that moves about. Calls from outside the card's own subnet are dropped.
- **TLS 1.3 only.** Both sides have a self-made certificate (P-256) whose private key never leaves the device; on the phone it lies in Android's
  keystore. After pairing each side knows the SHA-256 of the other's certificate and talks to nobody else. No resumed sessions.
- **Frames:** four bytes length, one byte kind (1 = JSON, 2 = kept for video), the rest. JSON objects have their name in `t`.
- **One schema:** [apps/phone/protocol.json](../apps/phone/protocol.json) names every message, every field and its longest value; both sides and the
  tests read this file. A field that is too long or of the wrong kind ends the connection. Unknown messages are ignored, so versions can differ.
- **Limits:** 2 KiB a frame until the phone is known, 512 KiB afterwards; 20 messages a second with a reserve of 200; four strangers at a time,
  ten seconds each.
- **Requests** carry a number `re`, and the answer has the same. Nothing is repeated by itself. A text to send has an id as well, and the phone
  sends each id once.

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
