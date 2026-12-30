# Shelf

Shelf is a desktop for Arch Linux and CachyOS that looks and works much like a Mac's: menu bar, Dock, search, an overview of all
windows, a file manager, settings, and apps of its own. It runs on KWin (Wayland) and is written in C++20 and Qt 6 / QML, with some Python.

**Shelf is not Apple's.** It has nothing to do with Apple Inc., which neither made, approved nor supports it. None of Apple's files are in
here: no fonts, icons, symbols, wallpapers, sounds, pointers or logos. macOS, Finder, Spotlight, Mission Control and other names in the code
and on the screen are Apple's trademarks; they say what a part is modelled on.

## How it looks

What you see is Shelf's own drawing or comes from free collections. The font is Inter, with JetBrains Mono in Terminal; both come from
Arch's packages. Icons, symbols, wallpapers, sounds, account pictures and pointers: [docs/icons.md](docs/icons.md). So it looks like a
relative of a Mac's desktop, not like a copy. Some comments speak of `apple-assets/`: a folder that isn't part of this, and nothing needs it.

## What to expect

It is young. It was made and is used every day on one computer (NVIDIA card with the open driver nouveau, two monitors). AMD, Intel,
NVIDIA's own driver and laptops are **untested on real hardware**; virtual machines with Arch and CachyOS work.

## Build it and try it in a window

On Arch Linux or CachyOS, up to date (`sudo pacman -Syu`). The first command installs what building and testing need, nothing of Shelf's:

```sh
sudo pacman -S --needed $(startdir=$PWD/packaging/arch/shelf bash -c '. packaging/arch/shelf/PKGBUILD; echo "${makedepends[@]}" "${checkdepends[@]}"') \
    base-devel bubblewrap fish libdbusmenu-gtk3 python-dbus python-gobject inter-font ttf-jetbrains-mono
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=ON -DSHELF_BUILD_KWIN=ON -DKDE_INSTALL_SYSCONFDIR=etc
cmake --build build
tools/dev/try.sh build
```

The last line opens Shelf in a window of the desktop you are using (it has to be a Wayland one). It has a home folder of its own, which is
thrown away when you close the window, and it can't change your files, settings or network, or shut the computer down: the head of
[tools/dev/try.sh](tools/dev/try.sh) says how. Your own desktop keeps some keys for itself, so use the mouse where a shortcut does nothing.

The tests: `tools/dev/safe-ctest.sh build`. More in [CONTRIBUTING.md](CONTRIBUTING.md).

## Install it

Only on a computer you can do without for a day, and with a backup. `bash install.sh` updates the system, builds, tests and installs
everything, and switches on what Shelf needs; the head of the file lists its options. Other desktops and their login screen stay.
`shelf-uninstall` takes it back. Read [docs/rollback.md](docs/rollback.md) first: it is the page for when something goes wrong.

## Services it talks to

Only when you use the part that needs them: Open-Meteo (Weather, for the city you typed in), the European Central Bank (currencies in
Calculator), Flathub and Arch's mirrors (App Store), the music service you chose, Mozilla's add-on page (lyrics in Music), and for Jarvis
Anthropic, or nobody when it runs on a model on your own computer. Shelf itself sends no reports to anybody.

## Licence

Shelf is free software under the [GNU General Public License, version 3](LICENSE). Some parts have other free licences: [LICENSING.md](LICENSING.md)
lists them. There is **no warranty**. If you pass on packages of Shelf, changed or not, pass on their sources too.
