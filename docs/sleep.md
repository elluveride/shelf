# Sleep: what went wrong on 8 December, the setting against it, and how to test

`shelf-sleep-check` says how the last sleep went and what the next one will do. It only reads.

## What happened

The kernel's own times (seconds after the start), boot 7d7731ef, 21:44:

| | |
|---|---|
| 705.2 | Sleep to RAM (`deep`, S3) starts |
| 713.1 | All programs are stopped; that took 7.8 s |
| 720.0 | Last step before the firmware takes over: `Wakeup pending. Abort CPU freeze`. S3 is called off |
| 721.4 | Everything is back, `PM: suspend exit`. No driver, nouveau included, logs an error |
| 721.4 | 0.04 ms later: `PM: suspend entry (s2idle)`. Nothing after it. The next start is 58 s later |

**Proven**

- systemd 262.2 made the second try. Its default is `SuspendState=mem standby freeze`: it writes the next word whenever one fails
  (`write_state()` in src/sleep/sleep.c; default in src/shared/sleep-config.c and in the comment in /etc/systemd/sleep.conf).
  A called-off S3 is such a failure, `standby` doesn't exist here (/sys/power/state: `freeze mem disk`), `freeze` is s2idle.
- systemd's developers call this a bug and changed the default to `mem` on 4 December 2026 (commit f9f775dd1525: "the quick
  second suspend attempt may trigger further driver problems"). It is in 262.3 and 263. Arch had 262.2 when this was written.
- S3 itself was never reached, so nobody knows yet whether this computer wakes up from it.

**Likely, not proven**

- That the hang is in s2idle. The journal can't tell "hung while going to sleep", "slept and couldn't be woken" and "hung while
  waking" apart; it can't even rule out that the power button came first.
- What called S3 off. From the kernel's source it was almost certainly an interrupt from a device that may wake the computer
  (drivers/base/power/wakeup.c; the other way, the wakeup count, isn't used by systemd), but the log doesn't name it. The Xbox controller is no proof: keyd saw its input device go, but the kernel
  logged no unplugging and reset it as a connected device on the way back. A key press in the 7.8 s of waiting is as possible.
  Candidates are the USB controllers, the keyboard and the port of the graphics card (GPP0). GPP0 is the known culprit for
  instant wake-ups on Gigabyte B550 boards (ArchWiki, Power management/Wakeup triggers).

**Known trouble that could still come**

- nouveau with GSP firmware on this very card: drm/nouveau issue 493 (RTX 3060, S3): the screen session dies within 75 s of
  waking, with `gsp: mmu fault queued` and `channel ... killed`. Reported on kernel 6.12. The suspend code for firmware 570.144
  was rewritten in September 2026 (commits 12f6eff11ccf to adb87c20081e, "Required for ampere"), and 7.3.7 has that. Whether it
  helps here, only a test shows.

## Step 1: no second try

A refused sleep then simply leaves the computer on. Nothing else changes; it counts from the next sleep, without a restart.

```sh
sudo mkdir -p /etc/systemd/sleep.conf.d
printf '[Sleep]\nSuspendState=mem\n' | sudo tee /etc/systemd/sleep.conf.d/50-shelf-sleep.conf
```

Undo:

```sh
sudo rm /etc/systemd/sleep.conf.d/50-shelf-sleep.conf
```

Shelf's packages bring the same file as /usr/share/shelf/sleep/50-shelf-sleep.conf, where nothing reads it. With systemd 262.3
or newer it is no longer needed and does no harm.

## Step 2: the test

Save everything first: if it doesn't wake up, only the power button helps. Unplug the Xbox controller. The first line sets an
alarm in the computer's clock that wakes it after a minute, the second puts it to sleep. Don't touch anything meanwhile.

```sh
sudo rtcwake -m no -s 60
systemctl suspend
```

Afterwards, also after a forced restart:

```sh
shelf-sleep-check
```

| It says | It means |
|---|---|
| slept and woke up | S3 works. Try once more, waking it with a key, then with the controller plugged in |
| did not go to sleep | Something woke it on the way. It names the interrupt; go to step 3 |
| never came back | S3 hangs too. Don't use Sleep until a newer kernel; turning the screens off is safe |
| After waking: the graphics driver reported errors | The nouveau problem above |

## Step 3: only if it still says "did not go to sleep"

Take the wake-up right from the graphics card's port. Try it until the next restart first (the line switches it over; the
second one shows `*disabled`):

```sh
echo GPP0 | sudo tee /proc/acpi/wakeup
grep GPP0 /proc/acpi/wakeup
```

If step 2 then works, keep it:

```sh
sudo cp /usr/share/shelf/sleep/90-shelf-wakeup.rules /etc/udev/rules.d/
```

Undo: `sudo rm /etc/udev/rules.d/90-shelf-wakeup.rules` and restart. Keyboard and power button still wake the computer.

## What Shelf does

- Sleep (Apple menu, Control Center, Spotlight) asks first if the computer never came back from the last one.
- After a refused sleep a notification says so.
- System Settings > General > About shows how the last sleep went.
