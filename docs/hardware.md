# Hardware: what Shelf needs, and what it does with yours

Shelf was built on one computer (Ryzen 5 4500, RTX 3060 on nouveau and NVK, two 1080p monitors, no battery). This page says what it
does on others, where each fact comes from, and what nobody has tried. **Untested** means exactly that: built from the documentation
or the source of the driver or of KWin, tried with stand-ins at best.

[live-usb.md](live-usb.md): try it from a USB stick, without installing.

`shelf-gpu-verify` prints what your graphics card is run by and whether Shelf can draw with it. It changes nothing.

## Installing

`install.sh` runs on Arch Linux and on what calls itself `ID_LIKE=arch` (CachyOS). x86-64 with systemd only.

| It finds | It does | Tried |
|---|---|---|
| NVIDIA's own driver (any `nvidia*` or `linux-*-nvidia*` package, or the module in use) | leaves it alone; warns if the module runs with `modeset=0`, which no Wayland desktop can use | with fakes |
| NVIDIA with nouveau | leaves it, adds Mesa's Vulkan driver (`vulkan-nouveau`) | with fakes; the owner's PC runs this pair |
| NVIDIA with no driver | sets up nouveau and NVK, says so, and names NVIDIA's own driver for newer cards (`nvidia-open`) and older ones | with fakes |
| AMD, Intel | adds `vulkan-radeon`, or `vulkan-intel` and `intel-media-driver` | with fakes |
| a card set aside for a virtual machine (`vfio-pci`) | leaves it alone | with fakes |
| `mesa-git`, `tuned-ppd`, `jack2`, PulseAudio, TLP | keeps them, and leaves out Shelf's counterpart | with fakes |
| another login screen (Plasma's, GDM, greetd, ...) | keeps it; `SHELF_LOGIN=shelf` puts Shelf's in its place | Plasma's and GDM in virtual machines; others with fakes |
| another desktop | keeps it, and leaves the Cmd-key layout off until the Setup Assistant asks, because keyd counts in every desktop | with fakes |
| NetworkManager in use | leaves the network setup alone. Otherwise it replaces systemd-networkd, iwd or dhcpcd at the next start | with fakes |
| systemd-boot, GRUB, Limine, rEFInd, CachyOS' `sdboot-manage` and `limine-mkinitcpio` | adds `quiet splash` where that boot loader takes its options from, or nothing if they are there | GRUB, Limine and systemd-boot in virtual machines ([vm-tests.md](vm-tests.md)); rEFInd with fakes |
| dracut or booster, Limine with checksums and no tool, less than 64 MB free in `/boot` | no boot splash, nothing about the start is changed | with fakes |

If the boot images or GRUB's menu can't be made with the splash, everything about the start is put back. The login screen is switched
last, so a failure before that leaves a computer that starts as before. `shelf-uninstall` takes all of it back ([rollback.md](rollback.md) 8).

**A DisplayPort screen that stays black after the login (nouveau).** The driver tries each connection speed once and tells nobody when
none worked; at a high refresh rate there is only one. `shelf-link-check` looks into the kernel's log a few seconds after the login and,
only after such a failure, sets a lower rate and the old one again, up to three times. If that doesn't help, the screen stays at the
lower rate and a notification says so. `/usr/lib/shelf/shelf-link-check --look` only says what it sees. By hand: turn the monitor off
and on. Seen once, on the owner's PC, 30 December 2026. After waking from sleep it doesn't look yet.

**The desktop or an app freezes or vanishes, and `journalctl -k` says `mmu fault queued` and `channel ... killed!` (nouveau).** Use Linux
7.3.8 or newer, better 7.3.11. Up to 7.3.7 a synchronous VM_BIND could return before its page tables were written ("drm/nouveau: do not
return early from a synchronous VM_BIND"). On the owner's PC with 7.3.7, KWin, Xwayland and Zen, with two different Mesa versions, lost
their channel 20 times from 16 to 30 December 2026. That this fix ends it is likely, not proven: there is no way to provoke the fault at will.
**Not the whole answer (31 Dec 2026):** on 7.3.11 with Mesa 26.3.3, KWin lost its channel again about two hours after the start (fault type 0, as in
most cases before). The cause is open; 7.3.8 or newer is still the better choice.
Again on 1 January 2027 at 09:24:35 (7.3.11, fault type 0) while a window was being moved; `shelf-kwin-rescue` replaced KWin after ten seconds.
The glass had changed its quality 4 s before. Most earlier kills had no such change before them, so that is not the cause by itself.

**The screen is frozen: what to do.** Wait 15 seconds. `shelf-kwin-rescue` waits for the kernel's or Mesa's line about a lost channel of this
session's KWin, gives it 3 seconds, asks it twice, and ends it if no answer comes; KWin's wrapper starts a new one. At most three times in ten
minutes. A locked screen stays locked. Ctrl+Alt+F3 doesn't work while KWin hangs, because KWin itself handles that key. If nothing happens, sign
in from another computer (if you set up ssh) and `kill -9` the process `kwin_wayland`; otherwise only the reset button is left.
Off: `systemctl --user mask --now shelf-kwin-rescue.service`; on again: `unmask`, then log in anew. What it did: `journalctl --user -u shelf-kwin-rescue`.
Tried in a virtual machine with a stopped KWin and a made-up kernel line (`tools/dev/vm/kwin-rescue.sh`): the desktop is back after 11 seconds, and
Finder's window stays. **Never tried with a real lost channel.** It can't see a KWin that answers but draws nothing, nor a stuck Xwayland.
Without the right to read the kernel's log (groups wheel, adm, systemd-journal) it goes by Mesa's line alone.

The driver switch `shelf-gpu-switch` (NVIDIA's own to nouveau) is a tool of its own. Nothing starts it but you, and it stops before the
first change on a setup it doesn't know.

Sources: CachyOS wiki, "Boot Manager Configuration"; README of limine-entry-tool (a first `KERNEL_CMDLINE` line replaces the options
from `/proc/cmdline`, `root=` included, so Shelf only extends one that is there); CachyOS' chwd profiles (package names, and
`10-chwd-kms.conf`, which changes `HOOKS` after `mkinitcpio.conf`); Arch's `nvidia-open`, `tuned-ppd` and `pipewire-jack` packages.

## Starting the session

What `startshelf` does, by what it finds in `/sys/class/drm`:

| Hardware | What happens | Tried |
|---|---|---|
| One card with Mesa's drivers (nouveau, amdgpu, i915, xe, virtio) | KWin's Vulkan device is switched off (`KWIN_DISABLE_VULKAN=1`), which saves 0.2 s. KWin uses it only to copy pictures between cards | nouveau: every day. Others: untested |
| NVIDIA's own driver | everything stays as KWin decides it. Shelf sets none of the variables old guides name (`GBM_BACKEND`, `__GLX_VENDOR_LIBRARY_NAME`): they break laptops with two cards, and aren't needed | untested; the tester's PC is the first |
| Two or more cards, or a screen on a card that can't draw (USB docks) | KWin keeps Vulkan, for the copies between them. KWin picks the card that has the built-in screen, else the one with most screens | virtual cards, drawn by the processor ([vm-tests.md](vm-tests.md)); real ones: untested |
| No render node (virtual machine without 3D, only the firmware's framebuffer) | KWin and Shelf draw with the processor | nested, with `/dev/dri` hidden; QXL and standard VGA in virtual machines |
| Only the firmware's picture (`nomodeset` where the firmware gives one) | the processor draws | the USB image's second menu line in a virtual machine, UEFI and BIOS |
| No card with a screen at all (NVIDIA's driver with `modeset=0`) | waits five seconds for a driver that is still loading, then goes back to the login screen and says why. KWin alone would wait for ever on a black screen | with a made-up `/sys` |

**When it can't start.** `startshelf` leaves a file in `/var/lib/shelf/session` until the shell has drawn the desktop. If it is still
there at the next login, that start failed, also when it ended with the power button.

1. The login screen says so and offers the other desktops in the power button's menu. (Only Shelf's own login screen. In every desktop a
   notification says it once.)
2. The next start leaves out Shelf's early start of KWin and the Vulkan setting. The one after that is **Safe Mode**: no glass, no Genie.
3. If KWin gives up (its wrapper tries ten times), the session ends instead of staying black: `shelf-kwin-gone.service`.
4. `~/.local/state/shelf/last-failed-start.txt` has the reason, the driver, and KWin's last lines.

Tried with a real KWin and shell in a private login (`login-session.py ... cases`: "KWin never works", "Safe Mode" and 16 others), and the
login screen with SDDM's real greeter in test mode. Not tried: a real failing driver.

**NVIDIA's own driver, what has to be true.** All of it is the default on current Arch and CachyOS:

| | Needed because | Source |
|---|---|---|
| Kernel mode setting: `nvidia_drm` with `modeset=1` | KWin only takes cards that can set a mode; without the option the driver doesn't offer that | KWin 6.8.4 `drm_backend.cpp` (`drmIsKMS`), NVIDIA's `nvidia-drm-drv.c` (`DRIVER_MODESET`). On by default: NVIDIA README 620, chapter 35; before version 560 set it by hand: ArchWiki, NVIDIA |
| GBM | KWin draws into GBM buffers; the driver brings its own backend, found by the driver's name | NVIDIA README 620, chapter 40 |
| Explicit sync | KWin offers it when the card can (`DRM_CAP_SYNCOBJ_TIMELINE`) and the kernel is newer than 6.7; the driver has the capability. Nothing to set | KWin `wayland_server.cpp`, `nvidia-drm-drv.c`; NVIDIA README 620, appendix L: Linux 6.8 or newer |
| `fbdev=1` for `nvidia_drm` | otherwise the firmware's framebuffer driver stays beside it: black screen or flicker | NVIDIA README 620, appendix L; on by default with Arch's `nvidia-utils` (ArchWiki) |

If the picture is wrong all the same, KWin has switches. Put one at a time into `~/.config/plasma-workspace/env/kwin.sh` as
`export NAME=1` and log in again: `KWIN_DRM_NO_AMS` (old mode setting), `KWIN_DRM_DISABLE_TRIPLE_BUFFERING`, `KWIN_DRM_NO_DIRECT_SCANOUT`,
`KWIN_FORCE_SW_CURSOR`. For a blank screen with HDR, NVIDIA names `nvidia_drm color_pipeline=0`.

## Glass and memory

Settings > Displays > Glass quality: Automatic, Full, Reduced or Off. Automatic is the default and goes by this computer:

| | What happens | Tried |
|---|---|---|
| The processor draws | Off. Menus, Dock and Control Center get solid surfaces, Shelf's apps too | nested, `/dev/dri` hidden |
| A graphics card, first login | starts at Full. Eight seconds later the blur of one whole screen is timed at both levels, and the level follows from that. The times are kept in `~/.local/state/shelf/glass.conf`, per card and screen size; delete the file to measure again | the code: nested, with the processor standing in for a card. No real card yet |
| Every later login | starts at the level that was found | the choice: unit test |
| While it runs | the glass goes down a level when it takes too long, and tries again later, as before | as before |
| No timer queries in the driver | only the measurement at the first login counts | untested |

Glass may take 1.5 ms per frame at 200 Hz and more, and 30 % of a frame on slower screens (5 ms at 60 Hz).

Closed panels give up their OpenGL context to save memory. Mesa's zink keeps a little of each one
([mesa-context-leak.md](mesa-context-leak.md)), so there it happens three times per kind of panel, as before. With other drivers Shelf
measures whether anything is kept, and goes on if not. Tried with made-up numbers only.

## Only what is there

| Hardware | There | Not there | Tried |
|---|---|---|---|
| Battery | menu bar, widget, Settings > Battery; two batteries count as one | absent. A wireless mouse's battery isn't the computer's | made-up `/sys`, nested; the kernel's `test_power` in a virtual machine |
| Wi-Fi, Bluetooth | Control Center, Settings, Spotlight | new accounts: absent. Accounts that used Shelf before: "Not Available", as always | made-up `/sys`, nested |
| Wi-Fi switched off | the switch stays, to switch it on again | | unit test |
| Brightness (backlight, or a monitor KWin can dim) | Control Center, Settings > Displays | as Wi-Fi | nested: absent only |
| Touchpad | Settings > Trackpad, also in Spotlight | absent | made-up `/sys` |
| Lid | KDE's power management decides; Shelf has no setting for it | | a made-up lid in a virtual machine: sleeps, and is locked afterwards. Real ones, and with a second screen: untested |
| Touch screen, fingerprint reader, light and motion sensors | Shelf has no settings for them. The lock screen lets a fingerprint reader through | nothing is shown | untested |

`onlyPresent=true` under `[State]` in `~/.config/shelf/shell.conf` is what makes the difference for new accounts. `shelf-firstrun` writes it
at the very first login. A Control Center somebody has arranged is never changed.

**Activity Monitor > GPU History**

| Driver | Memory | Load | From | Tried |
|---|---|---|---|---|
| nouveau | yes | no | the kernel (ioctl) | every day |
| amdgpu | yes | yes | `/sys` | made-up `/sys` |
| NVIDIA's own | yes | yes | `libnvidia-ml.so.1`, opened only where that driver runs | a stand-in library |
| i915, xe | no, it is the computer's | your own programs only | `/proc/*/fdinfo` | made-up `/proc` |

With several cards it is the one with memory of its own. A card that sleeps is left asleep.

**Activity Monitor > % GPU, GPU Time**: `/proc/<pid>/fdinfo`, for your own programs. amdgpu and i915 give both, xe the load only (it counts
cycles), nouveau and NVIDIA's own driver neither: a dash. Tried with made-up `/proc` trees.
