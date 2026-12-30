# Shelf, the source code

Shelf is a desktop for Arch Linux and CachyOS. This is what the packages of the same version were built from.

## Licence

Shelf is free software: you may run it, look into it, change it and pass it on, under the
[GNU General Public License, version 3](LICENSE). A few parts have other free licences: [LICENSING.md](LICENSING.md) lists them.
There is **no warranty**. If you pass on packages of Shelf, changed or not, pass on their sources too.

Shelf has nothing to do with Apple, and none of Apple's files are in here. The icons, symbols, wallpapers, sounds and pointers are
Shelf's own drawings or come from free collections. Where a text here speaks of `apple-assets/`: that folder isn't part of this.

## Build it

On Arch Linux or CachyOS, as your normal user:

```sh
bash install.sh               # updates the system, builds, tests and installs everything (30 to 90 minutes)
```

or only the packages:

```sh
cd packaging/arch/shelf && makepkg -s
```

Some notes in the code point to documents that aren't in here: plans and measurements of the computer Shelf is made on.
The way back when something breaks: [docs/rollback.md](docs/rollback.md).
