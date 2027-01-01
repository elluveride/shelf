# Packages from the AUR in the App Store

The AUR holds build files written by strangers, not finished programs. The App Store has it as a section of its own, next to Arch
Packages, and says so on every page. Code: `apps/appstore/src/{aurclient,aurbackend,packages}.*`, `qml/{ReviewSheet,LogSheet,PackagePage}.qml`.

## What happens, in this order

1. **Look up** the package at aur.archlinux.org. No account, no helper such as yay.
2. **Fetch the build files** with git, as text. Nothing of them runs, and they are never checked out: attributes of the repository could
   make the files on the disk differ from the ones shown. Links and submodules are refused.
3. **Work out what else is needed** from `.SRCINFO`: Arch's packages first, then the AUR. If pacman can't tell whether Arch has a
   package, the store stops; a stranger's package must not take its place.
4. **The user reads the files and agrees.** Every package of the AUR that would be built is there. For one that was installed from here
   before, the changes since then are shown. Invisible and direction-changing characters and long runs of spaces are made visible.
   A new maintainer, no maintainer, hardly any users, "out of date" and a package younger than 30 days are said.
5. **Build** as the user, never as root, in a sandbox (bubblewrap). What was shown is what is built: both come from the same commit.
6. **Install** with pacman as root (`pkexec pacman -U`), with the administrator password every time. Not with PackageKit, which takes
   `SigLevel` for local files as well instead of `LocalFileSigLevel` and so refuses everything built here (1.4.1). Packages that would be removed are named first; Shelf's
   own are never replaced.

## What a build can see

The system read-only, the network, and a folder of its own. Not the home folder, the desktop's sockets, D-Bus or other processes.

- **The network stays on**, because many builds download. So a build reaches the internet and services on this computer that listen on
  127.0.0.1 without a password.
- **Installing runs as root.** A package's `.install` script and its files get full rights then, as with every AUR helper. The sandbox
  protects the building, the reading protects the rest.
- **Signing keys** are fetched only after a question, from keyserver.ubuntu.com. Only whole fingerprints in `.SRCINFO` count: anything
  else could name a file of the user's and carry it into the build.

## Updates

They are listed under Updates in a part of their own and are not in Update All, since the changes want reading. Software Update in
Settings and `shelf-update` don't touch them and say so. For `-git` packages the AUR's version number says nothing about new commits.

## Limits

- Packages needed only for building stay installed, marked as chosen by the user.
- `check()` of a package isn't run.

## Tests

- `tst_appstore_aur`: made-up AUR, pacman, makepkg and PackageKit; one test with the real makepkg and a made-up package.
- `tools/dev/appstore-aur.py`: the window, with real clicks, against the stand-ins in `tools/dev/aur/`.
- `tools/dev/packagekit/store-e2e.sh`: finished packages through the real PackageKit in a sandbox.

- `build/bin/aurlook <package>...`: the real AUR up to the review, which it declines. Nothing is built.

Not tried: building and installing a package of the real AUR on a real PC.
