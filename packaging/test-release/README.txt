Shelf @VERSION@ - test version
==============================

Shelf is a desktop for Arch Linux and CachyOS that looks and works much like a Mac's. This is an early test version: things will
break. Don't put it on a computer you need for something important this week.

You don't have to do anything clever. Read part 1 and 2 before you start, and keep part 3 where you can read it WITHOUT this
computer: take a photo of it with your phone.

It was built for KWin @KWIN@ and Qt @QT@. The installer checks whether that fits your computer.


1. FIRST, A BACKUP

  - Copy the files you care about to another disk or a USB stick. Really do it.
  - CachyOS with Btrfs can take a snapshot of the system, which is quick:

        sudo snapper -c root create -d "before Shelf"

    ("Unknown config" or "command not found" means that yours isn't set up for it. The copy of your files is what counts.)
  - Keep the desktop you have now, for example Plasma. It stays installed, and it is your way back.


2. INSTALL

  1. Open a terminal in this folder. In Dolphin: right-click on an empty spot, "Open Terminal Here".
  2. Type this and press Return:

        bash install.sh

  3. It says what it is going to do and asks. Type y and Return. Then type your password; you won't see it while you type.
     pacman asks a few times too: Return means yes.
  4. It downloads up to 2 GB and takes about 10 minutes.
  5. Restart the computer.
  6. On the login screen, look for the list of desktops. On CachyOS it is right under the password: "Desktop Session: Plasma
     (Wayland)". Click it and choose "Shelf". Then sign in as always. The Setup Assistant opens and asks how you want things.

  What it doesn't touch: your files, your login screen, your other desktops, your graphics driver, your boot menu.
  What it does change: it updates the whole system first, as "sudo pacman -Syu" does, and adds packages.


3. GO BACK

  JUST FOR NOW
        Log out (menu at the top left) and choose "Plasma (Wayland)" in the same list on the login screen.

  THE SCREEN STAYS BLACK AFTER THE LOGIN
        1. Wait half a minute.
        2. Hold the power button until the computer is off. Switch it on again.
        3. On the login screen, choose "Plasma (Wayland)". You are back where you were.
           Or try Shelf once more: after a start that failed it leaves out what could be the reason, and after two it starts
           in a safe mode without effects. "Shelf (Safe Mode)" is in the list too.

  THERE IS NO LOGIN SCREEN, OR YOU CAN'T SIGN IN
        1. Press Ctrl + Alt + F3. A black screen with "login:" appears.
           (If you see a desktop or nothing instead: Ctrl + Alt + F4, then F5.)
        2. Type your user name, Return, your password, Return.
        3. Type   shelf-report             and Return. (It helps us find out why.)
        4. Type   shelf-uninstall --apply  and Return, and your password again.
        5. Type   systemctl reboot         and Return.

  EVEN THAT DOESN'T HELP (CachyOS with the Limine boot menu and Btrfs)
        Restart. In the boot menu go to "CachyOS", then "Snapshots", and pick one from before Shelf. The computer starts as it was
        then, for this one time; CachyOS asks whether you want to keep it.

  TAKE SHELF OFF FOR GOOD
        shelf-uninstall            shows what it would do
        shelf-uninstall --apply    does it. Then restart.

        Your files stay. Packages that came along stay as well; a list of them is written into your home folder.


4. WHEN SOMETHING IS WRONG, SEND US THIS

  Run this right after it happened. It works from another desktop or the black text screen too:

        shelf-report

  (or  ./shelf-report  in this folder, if Shelf isn't installed). It writes the file shelf-report.txt into your home folder and
  sends nothing. It takes out your name, the computer's name, networks, addresses and names of files. Please look through it
  yourself. Then send us

    - shelf-report.txt
    - what you did, what happened, and what you expected
    - whether it happens every time
    - a photo or screenshot, if there is something to see. Check what else is in the picture.

  "It works" is good to know as well: tell us your graphics card and what you tried.


5. UPDATES

  Update your computer as you always do. When KWin gets a new version, Shelf's glass and title bars switch themselves off until
  there is a Shelf built for it. Everything else keeps working. Ask for a new test version then, and run its install.sh: your
  settings stay. If the new one is worse,  shelf-update --rollback  brings the one before back.


6. GOOD TO KNOW

  - Nothing of Apple's is in here. Some icons and pictures are simple stand-ins, and the font is Inter.
  - Alt can work like the Mac's Command key (Alt+C copies). The Setup Assistant asks; it is off until you say so.

  NOT TESTED YET
  @UNTESTED@


7. LICENCE

  Shelf is free software under the GNU General Public License, version 3 (file LICENSE; LICENSING.md names the parts with other
  free licences). You may use it, look into it, change it and pass it on under that licence. There is no warranty.

  The complete source code is in this folder:  source/shelf-@VERSION@-source.tar.gz
  If you give these packages to somebody, give them that file too.
