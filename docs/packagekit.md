# Arch's packages in the App Store

The App Store shows Flathub's apps and those of Arch's repositories behind one Get / Open button; "Move to Trash" in the Apps view
uninstalls both kinds. The AUR is a section of its own: [aur.md](aur.md). Code: `apps/common/packagekit.{h,cpp}` (D-Bus client), `apps/appstore/src/packagekitbackend.cpp`,
`shell/backend/appremover.cpp`. The catalog is the package `archlinux-appstream-data`.

## Rules, and why

- **No partial updates.** Arch supports a new package only on an up-to-date system. PackageKit's `InstallPackages` queues all
  updates but takes the package lists as they are (old ones: files the mirrors no longer have). `UpdatePackages` with the new
  package's id fetches the lists, updates everything and installs it, in one step behind one password. If the password isn't
  given, not even the lists have changed, so a later `pacman -S` in Terminal is no partial update either.
- **Nothing by surprise.** Before that the store asks what would be updated (`GetUpdates`, no password, separate lists) and says so.
- **A new KWin or Qt goes through `shelf-update`.** Shelf's KWin plugins fit one version; the store refuses when the version (not
  only Arch's package release) of kwin, kdecoration, qt6-base or qt6-declarative would change.
- **"No updates" has to be true.** Without a network `GetUpdates` reports success with an empty or old list. Only lists that were
  really fetched get a new `/var/cache/PackageKit/alpm/*.db.timestamp`; without one the store stops with a message.
- **Always a password.** PackageKit's polkit rule lets administrators update without one. `49-shelf-packagekit.rules` sorts
  before it and asks (kept for a few minutes, like every administrator password).
- **Removing** never takes what depends on the app (`allow_deps` false) and names what only it needed. pacman's dry run says which;
  PackageKit's own would ask for the password already. Packages of Shelf are refused.
- `UpdatePackages` with an empty list is an error; for the system alone the store passes one of the updates.

## The same app in both

Discover and the category pages show Flathub's apps only. Arch's are under Arch Packages: the apps, and every other package by name. In the
search each result says where it comes from. Same = same id, or same name and same last part of the id.

## Tests

- `tst_appstore_packagekit`: the store against a stand-in for PackageKit on a private bus.
- `tools/dev/packagekit/rig.sh <dir> tools/dev/packagekit/store-e2e.sh build`: the store's backend against the real daemon, in a
  sandbox without a network, with a made-up system and repository.
- `tools/dev/appstore-arch.py`: the window, with real clicks.

Not tried: a real installation on a real PC, and closing the App Store during one (PackageKit stops a download then, and finishes
once packages are being written).
