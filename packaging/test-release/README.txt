Shelf @VERSION@ - test version
==============================

Shelf is a desktop for Arch Linux and CachyOS that looks and works like a Mac's. This is an early test version, for people who can
live with things that break. It holds nothing of Apple's: some icons and pictures are simple stand-ins.

It was built for KWin @KWIN@ and Qt @QT@.


1. BEFORE YOU INSTALL

  - Make a backup of your files on another disk.
  - If your computer makes system snapshots (many CachyOS installations do, with Btrfs and Snapper), make one now:
        sudo snapper -c root create -d "before Shelf"
  - Have another desktop installed, such as Plasma. It stays, and it is your way back. Without one, Shelf installs Plasma.
  - Know how to reach a text console: Ctrl + Alt + F3 (Ctrl + Alt + F1 or F2 goes back).


2. INSTALL

  Open a terminal in this folder and run

        bash install.sh

  It says what it will do and asks before it starts. It takes about 10 minutes and downloads up to 2 GB. Then restart, and choose
  "Shelf" in the list of sessions on your login screen. The Setup Assistant opens and asks how you want things.

  Your login screen, your other desktops, your graphics driver and your boot loader are not changed.

  Shelf uses the free fonts Inter and JetBrains Mono. If you want Apple's own, this gets them from Apple's site, under Apple's terms:

        shelf-assets fetch-fonts


3. GO BACK

  For now:      log out and choose your old desktop at the login.
  For good:     shelf-uninstall            shows what it would do
                shelf-uninstall --apply    does it. Then restart.

  Your files stay. Packages that came along (KWin, fonts and the like) stay too; a list is written into your home folder.

  If the screen stays black after the login:
    - Restart with the power button and sign in to Shelf again: after a start that failed, Shelf leaves out what it does for speed, and
      after two it starts in a safe mode without effects.
    - Or choose your old desktop. "Shelf (Safe Mode)" is in the list as well.
    - If there is no login screen at all: Ctrl + Alt + F3, sign in, run  shelf-uninstall --apply , then  systemctl reboot


4. WHEN SOMETHING IS WRONG

  Run this, best right after it happened, also from another desktop or a text console:

        shelf-report

  (or  ./shelf-report  in this folder, if Shelf isn't installed). It writes shelf-report.txt into your home folder. Nothing is
  sent by itself. It takes out your name, the computer's name, networks, addresses and names of files. Please look through it, then
  send it together with

    - what you did, what happened, and what you expected,
    - whether it happens every time,
    - a photo or screenshot if it is something to see. Mind what else is in the picture.


5. UPDATES

  Update your computer as you always do. When KWin or Qt gets a new version, Shelf's glass and title bars switch themselves off until
  there is a Shelf built for it. Everything else keeps working. Ask for a new test version then, and run its install.sh: your
  settings stay.  shelf-update --rollback  goes back to the version before.


NOT TESTED YET

  @UNTESTED@
