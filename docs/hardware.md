# Hardware: what Shelf needs, and what it does with yours

Shelf was built on one computer (Ryzen 5 4500, RTX 3060 on nouveau and NVK, two 1080p monitors, no battery). This page says what it
does on others, where each fact comes from, and what nobody has tried. **Untested** means exactly that: built from the documentation
or the source of the driver or of KWin, tried with stand-ins at best.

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
| another login screen (Plasma's, GDM, greetd, ...) | keeps it; `SHELF_LOGIN=shelf` puts Shelf's in its place | with fakes |
| another desktop | keeps it, and leaves the Cmd-key layout off until the Setup Assistant asks, because keyd counts in every desktop | with fakes |
| NetworkManager in use | leaves the network setup alone. Otherwise it replaces systemd-networkd, iwd or dhcpcd at the next start | with fakes |
| systemd-boot, GRUB, Limine, rEFInd, CachyOS' `sdboot-manage` and `limine-mkinitcpio` | adds `quiet splash` where that boot loader takes its options from, or nothing if they are there | with fakes |
| dracut or booster, Limine with checksums and no tool, less than 64 MB free in `/boot` | no boot splash, nothing about the start is changed | with fakes |

If the boot images or GRUB's menu can't be made with the splash, everything about the start is put back. The login screen is switched
last, so a failure before that leaves a computer that starts as before. `shelf-uninstall` takes all of it back ([rollback.md](rollback.md) 8).

The driver switch `shelf-gpu-switch` (NVIDIA's own to nouveau) is a tool of its own. Nothing starts it but you, and it stops before the
first change on a setup it doesn't know.

Sources: CachyOS wiki, "Boot Manager Configuration"; README of limine-entry-tool (a first `KERNEL_CMDLINE` line replaces the options
from `/proc/cmdline`, `root=` included, so Shelf only extends one that is there); CachyOS' chwd profiles (package names, and
`10-chwd-kms.conf`, which changes `HOOKS` after `mkinitcpio.conf`); Arch's `nvidia-open`, `tuned-ppd` and `pipewire-jack` packages.
