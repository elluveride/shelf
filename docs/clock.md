# The clock is hours off after a start

Windows keeps the computer's hardware clock in local time, Arch in UTC. Whoever ran last leaves its own kind of time behind.
So it is **not every start**, only those after Windows: of the 17 starts in the journal (8 to 24 December) 10 were 7 hours behind
and 7, all after Arch itself, were right. Windows sees the opposite: after Arch it starts 7 hours ahead.

On Arch the network puts it right about 40 s after the start (systemd-timesyncd's second try, 30 s after the first, which comes
before the network is up). If you log in before that, the clock jumps in the running session: 6 of those 10 starts.

## The fix (your choice; Shelf changes nothing)

**A. Windows uses UTC too. Recommended.** In Windows, in a command prompt opened as administrator:

```bat
reg add "HKLM\SYSTEM\CurrentControlSet\Control\TimeZoneInformation" /v RealTimeIsUniversal /t REG_DWORD /d 1 /f
```

Undo: `reg delete "HKLM\SYSTEM\CurrentControlSet\Control\TimeZoneInformation" /v RealTimeIsUniversal /f`

- Good: both systems are right from the first second, also when you travel. It is what the ArchWiki recommends.
- Bad: needs one visit to Windows; the BIOS shows UTC; a Windows reinstall forgets it.

**B. Arch uses local time too.**

```sh
sudo timedatectl set-local-rtc 1
```

Undo: `sudo timedatectl set-local-rtc 0`

- Good: one command, Windows stays as it is.
- Bad: systemd calls it "not fully supported" because of time zone and daylight saving changes. Arizona has no daylight saving,
  so here only travelling would hurt. Linux then no longer corrects the hardware clock by itself; Windows does.

Do only one of the two. With both, the clock is wrong by 7 hours the other way.

## What Shelf does when the clock jumps

`ClockWatch` (shell/backend/minuteclock.h) hears from the kernel when the clock is set. `tools/dev/clock-jump.py` sets it by
7 hours both ways in a nested session.

| | |
|---|---|
| Menu bar clock, calendar, world clock | right at once |
| Light and dark by time of day, Focus schedules | at once (before: up to a minute late) |
| Notifications | keep their age (before: "7 hours ago" for one that had just come, or "now" for 7 hours) |
| Clipboard history | keeps its 8 hours (before: entries over an hour old were gone early) |
| Recent Items > Clear Menu | what was cleared stays cleared |
| Weather | a forecast "from the future" is fetched again (before: not for 7 hours) |
| Night Shift | KDE's own service follows the clock (KSystemClockSkewNotifier) |
| Jarvis timers and "remind me in" | count on the boot clock, so a jump neither fires nor loses them. Jarvis has no reminders for a time of day |
| shelf-record | counts a session's day back from its end; a crash before the jump gets the right day |
