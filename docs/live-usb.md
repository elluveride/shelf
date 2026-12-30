# Try Shelf from a USB stick

Shelf starts from the stick, and nothing is installed. It shows in a few minutes whether Shelf runs on your graphics card. When you
restart without the stick, your computer is as before.

You need a USB stick of 4 GB or more (**everything on it is erased**), the file `shelf-live.iso`, and a 64-bit PC with 4 GB of memory;
8 GB is better. So far it was started in virtual machines only: you may be the first with a real computer.

## 1. Write it onto the stick

Copying the file onto the stick is not enough; it has to be written by a program.

- **Windows:** [Rufus](https://rufus.ie). Choose the stick and the file, press Start, and pick **"Write in DD Image mode"** when it asks.
- **Mac, Windows or Linux:** [balenaEtcher](https://etcher.balena.io). Choose the file, the stick, Flash.
- **Linux, in a terminal:** find the stick by its size and name, then write to the whole stick, not to a part with a number:

  ```sh
  sha256sum -c shelf-live.iso.sha256                      # the download is complete
  lsblk -d -o NAME,SIZE,MODEL,TRAN                        # the stick says "usb"
  sudo dd if=shelf-live.iso of=/dev/sdX bs=4M conv=fsync status=progress
  ```

  **Look twice at the name behind `of=`.** The wrong one erases a disk of your computer.

## 2. Start from it

1. Put the stick in, and restart. Press the key for the boot menu while the computer starts: often F12, F11, F8 or Esc.
2. Choose the stick. If it is there twice, take the line with "UEFI".
3. In the menu press Return for **"Shelf, to try (nothing is installed)"**, or wait eight seconds. White text runs over the screen; from
   a slow stick this takes a minute or two. Then the desktop comes, without a password.

**It says "Secure Boot" or "Security Violation":** the stick isn't signed, so Secure Boot has to be off in the firmware's settings while
you try it. On a Windows computer with BitLocker or "device encryption", **get your recovery key first** (account.microsoft.com, Devices):
Windows may ask for it after this change. Turn Secure Boot on again afterwards.

**The screen stays black for more than three minutes:** hold the power button, start again, and choose the second line, **"Shelf with basic
graphics"**. It uses no driver for your card, so it is slow and without glass, but you can write the report from there. That it was
needed is just what we want to know.

Leave the stick in all the time. If a password is asked for (lock screen, after logging out), it is `shelf`; the account is `guest`.

## 3. What to try

Windows and the Dock, Spotlight (Windows key + Space), Control Center, a video in Firefox, a second screen, sound, Wi-Fi. It is slower
than an installed Shelf, because every program is read from the stick, and what you save goes into the memory.

## 4. What to send back

Also when all is well: that is just as good to know.

1. Open Terminal (Windows key + Space, type `terminal`, Return), type `shelf-report` and press Return.
2. It writes `shelf-report.txt` into the home folder and sends nothing. Names, networks, addresses and names of files are taken out;
   please look through it yourself.
3. Get the file off the computer **before you restart**, because then it is gone: onto a second USB stick, or through your mail in Firefox.
4. Send it with a few words: the computer or graphics card, whether you needed the second line of the menu, what worked, what didn't. A photo
   of the screen helps if something looks wrong.

If nothing works, a photo of the last thing on the screen is enough.

## NVIDIA cards

The stick has the open driver, nouveau with Mesa's NVK, and **not NVIDIA's own**. So on an NVIDIA card it answers only half of the question:

- It shows whether Shelf runs with the **open** driver. It says nothing about NVIDIA's own driver, which most CachyOS computers with such a
  card use and which Shelf's installer leaves in place. That needs an installation (or a photo of a working one).
- **RTX and GTX 16 cards:** should run at full speed. Tried on one, an RTX 3060, and there with an installed Shelf, not from the stick.
- **GTX 900 and GTX 10 cards:** the open driver can't raise their clock, so they stay slow. With NVIDIA's driver they would be faster.
- **Older cards, and brand-new ones:** unknown.
- **Laptops with two graphics cards:** should use the one that has the built-in screen. Unknown so far.

AMD and Intel cards have the same drivers on the stick as in an installation.

## What it doesn't touch

It is somebody's computer, so the system on the stick

- mounts none of its disks and uses no swap on them; they are read-only for it, all but what is plugged in by USB, and Finder doesn't
  show them;
- doesn't assemble RAID or LVM;
- doesn't set the computer's clock. (A Linux system usually sets it to UTC, and Windows shows the wrong time afterwards.) The time in the
  menu bar comes from the network, for the running system only;
- leaves the firmware's settings, the mark of a system that sleeps on the disk (hibernation) and its boot loader alone.

It can't install Shelf. That is what the test release is for.

## Making the image

Shelf's packages without Apple's files go in, never the usual ones. Building needs root, so it happens in a virtual machine
([vm-tests.md](vm-tests.md)):

```sh
tools/dev/vm/live.py build OUT/build/pkgs DIR             # OUT: from test-release.sh. DIR/shelf-live.iso, its checksum, this page
tools/dev/vm/live.py check SHOTS DIR/shelf-live.iso       # starts it from a virtual stick; also with --bios, --basic, --card
```
