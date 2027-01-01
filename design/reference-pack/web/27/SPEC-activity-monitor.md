# macOS 27 Golden Gate: Activity Monitor (measured pt spec)

Sources
- **S** = `27-Golden-Gate-Activity-Monitor.png` (512 Pixels), 2144 x 1764 px, 2 px = 1 pt, window from px 112/76, 960 x 770 pt. Light, CPU tab.
  The only source that is macOS 27 at full sharpness. Its numbers are measured (numpy, ink boxes, ±0.5 pt).
- **T** = pictures of macOS 27 on taskmanagermac.com (CPU and Memory, 1428 x 811 px, 1 px = 1 pt, partly drawn over), and its panels at 2x.
- **V** = a screen video of macOS 27 on YouTube (NpPmmELBGzM): the other tabs, menus, alert, info window. Compressed: colours ±10, places ±2 pt.
- **O** = older systems: How-To Geek (2020), AppleInsider (2023), eclecticlight.co. Used for the CPU and GPU windows only.
- **G** = Apple's Activity Monitor User Guide (the pages for CPU, memory, energy, disk, network, GPU, quitting, the Dock icon, diagnostics).

None of these pictures is in git. "est." below = not measured on S. No source shows Dark Mode: all dark colours are estimates that follow
the system's window, label and separator colours. Tokens: `activityMonitor` (colours and metrics) in `design/tokens.json`.

Check again: `tools/dev/activity-e2e.py` makes the captures at 2x; the numbers in "ours" come from the same script as those of S.

---------------------------------------------------------------------------------------------------
## 1. Window and toolbar (S)

| part | macOS 27 | ours before | ours now |
|---|---|---|---|
| window | 960 x 770 | 960 x 720 | 960 x 770 |
| traffic lights | x 19-33, 42-56, 65-79; y 19-33 | same | same |
| title ink | x 108.5-211, y 13.5-26.5, #4D4D4D, 13 bold | #262626 | x 108.5-212, same y and colour |
| subtitle ink | x 109-180, y 30-40, #808080, 11 | x 108.5-177 ("All Processes"), y 29 | x 109-179.5, y 30-40 |
| stop + info capsule | x 256-330, y 8-44 | 263-325 | 256-330 |
| stop glyph / info glyph | 267-283.5 (octagon) / 302.5-319; #ACACAC when off | 270-287 (circle) / 301-318 | 267-283.5 / 302.5-319; #AEAEAE |
| more button | 338-383.5; dots 346-363, arrow 368.5-376 | 345-378 | 338-383; 345.5-362.5, 368-375.5 |
| tabs capsule | 390.5-761.5 | 398-... | 391-761 |
| selected tab | pill 395-463 x 28 high, #E5E5E5-#E9E9E9 | 402-470 | 395-463, #E5E5E5 |
| tab words | CPU 416-441.5, Memory 479-527, Energy 556.5-597.5, Disk 638.5-663.5, Network 699-748.5; black | 422.5, 482.5, 556.5, 635, 693.5; #262626 | 416.5-441.5, 479-527, 556.5-596.5, 637.5-662.5, 699-748; black |
| search field | 768.5-952.5; lens 780-792.5, "Search" 801.5-843.5, #7D7D7D | lens 785, text 810.5 | 769-952; 780-792.5, 801.5-842.5, #7D7D7D |
| capsule edge | #BFBFBF at the round ends, paler along top and bottom | #E8E8E8 all round | #C2C2C2, the same way |

Wider and narrower (T, one size only, est.): of every point over 960, about a quarter goes left of the buttons, a good third between tabs
and search field, the rest into the field. Under 960 the search field shrinks first, then the tabs, then the title goes.
A window behind others (T): lights, capsules and words are grey (#F0F0F0, pill #DDDDDD, words #A0A0A0); the header stays black.

## 2. Table (S)

| part | macOS 27 | ours before | ours now |
|---|---|---|---|
| header words | y 62-70, 11 pt, #272727, sorted one semibold | y 61.5-69.5 | y 62-70, #262626 |
| sort arrow | x 318-325 of the column ending at 333, #9F9F9F | #7F7F7F, 4 pt nearer | same place in its column, #9F9F9F |
| header line | y 79-80.5, #E5E5E5 | 1 pt | same as macOS |
| separators | 1 x 16 pt, #EBEBEB | #E5E5E5 | #E5E5E5 |
| room under the header | 4 pt | none | 4 pt, scrolls away with the rows |
| rows | 24 pt, white and #F4F5F5, to both edges | 24 pt | same |
| names | from x 54.5, also without an icon | from 30.5 | 54.5 |
| icons | 15 pt, x 28-44 | none | same |
| columns (right edges) | 241, 333, 420, 497, 612, 717, 809, 901, 960 | ended at 660 | name takes what the others leave; the others have macOS's widths |
| numbers | right, 10.5 pt before the column's edge | | same |
| selected row | about #0064E1, words white (V, est.) | accent colour | #0064E1; dark #0059D1 |

Where scroll bars are always there (T; a PC with a mouse): stripes and selection are rounded, 10 pt from the left and 27 pt from the right
edge, and the last column ends before the bar. macOS draws a wide bar with a pale track there. Ours is Shelf's thin bar without a track,
which is what the owner asked for.

### Which icon a process gets
| macOS 27 (S, V) | ours |
|---|---|
| an app: its icon and its name | the same, by the app's scope (cgroup), Flatpak id or program, from the `.desktop` file; drawn by Shelf's icon resolver |
| extensions and helpers of an app: a grey building brick | Shelf's own drawing of one, for an app's other processes |
| system programs with a bundle: a pale generic icon | the generic app icon, for the window manager, the shell and the portals |
| daemons: none, names stay aligned | the same |

## 3. Columns and where the numbers come from

| tab | macOS 27 at first | ours at first | not the same because |
|---|---|---|---|
| CPU | Process Name, % CPU, CPU Time, Threads, Idle Wake Ups, Kind, % GPU, GPU Time, PID | without Idle Wake Ups | see below |
| Memory | Process Name, Memory, Threads, Ports, PID, User | without Ports | Mach ports don't exist on Linux |
| Energy | App Name, Energy Impact, 12 hr Power, App Nap, Graphics Card, Preventing Sleep, User | App Name, Energy Impact (always a dash), Preventing Sleep, User | no record of 12 hours, no App Nap, no second card to choose; for the dash see below |
| Disk | Process Name, Bytes Written, Bytes Read, PID, User | the same | |
| Network | Process Name, Sent Bytes, Rcvd Bytes, Sent Packets, Rcvd Packets, PID, User | the same numbers per network interface | `/proc` has no network counter per process |

More columns to choose (right click on the header, View > Columns): User, Memory, Private Mem, Shared Mem, Swapped, and the other tabs' ones.
No source shows macOS's full list of a tab, so only the columns named in the table above were compared.

- **Idle Wake Ups**: off, and named in the columns menu as not available. The kernel counts them only for tracing tools that need root
  (`perf`, tracepoints). Voluntary context switches, which everybody may read, count every wait for a file or a lock too: a different number.
  They are in the info window under their own name.
- **% GPU, GPU Time**: `/proc/<pid>/fdinfo` (`drm-engine-*`, `drm-cycles-*`). Drivers that write it: amdgpu, i915, xe. nouveau (this PC) and
  NVIDIA's own write nothing: a dash. Only made-up files were tried, no such card.
- **Kind**: what the program file is: x86_64, 32-bit, Flatpak, AppImage, Wine, Kernel. Only for one's own processes, a dash for others.
- **Energy Impact**: no figure per process that a user may read. A dash in the table, and the sentence "Not available..." below it.
  A computer with a battery gets its charge and the time left instead (made-up `/sys` only).
- **Preventing Sleep**: logind's inhibitors.
- **Memory**: resident memory, with what is shared. macOS's "Memory" (footprint) leaves that out, so sums differ. Private Mem is near it.

## 4. Bottom panel (S; Memory from T at 2x, Disk and Network from V, est.)

| part | macOS 27 | ours before | ours now |
|---|---|---|---|
| table's lower edge to the box | 13 pt | 13 | 13 |
| box | 580 x 90, centred, corner 5, lines #C6C6C6 | 580 x 90 | 580 x 90 |
| thirds | 198 / 184 / 198 | equal | 198 / 184 / 198 |
| left words / numbers | x 202.5 / end at 377.5 | 203 / 371 | 202.5 / 377 |
| right words / numbers | x 582.5 / end at 757.5 | 588 / 757 | 582.5 / 757 |
| rows | 20 pt, line under each but the last; on the right under the last too | no line under the last | as macOS |
| "CPU LOAD" | 9 bold, #808080, y 674.5-681 | | same |
| graph | newest right, 3 pt a sample, system below (#FF383C), user on top of it (#00C0E8), filled | filled paler | same colours, fill 30 % (est.) |

- Memory (T): MEMORY PRESSURE left, one filled area, green, yellow or red; the figures in the middle; the parts of Memory Used on the right,
  18 pt apart without lines, and the line between bends towards "Memory Used". **Ours means something else**: the height is the share of memory
  in use, the colour goes by Linux's pressure figures (PSI: yellow from 10 % of the time lost waiting, red when everything waits or less than
  3 % is free). Apple doesn't publish its formula.
- Disk, Network (V): the graph's title is a menu (IO or Data, Packets or Data); reads and received above the middle line, the others below.
- Energy (G): charge, time left and its history only on a laptop. Ours without a battery: one box with the sentence named above.

## 5. Menus (V, G)

| macOS 27 | ours |
|---|---|
| View > Columns, Dock Icon, Update Frequency (1, 2, 5 s; 5 at first) | the same |
| View > All, All Hierarchically, My, System, Other User, Active, Inactive, GPU, Windowed, Selected Processes | the same; "My Processes" at first, as in S. "GPU Processes" is off where the driver tells nothing |
| View > Applications in last 12 hours; Processes, by GPU | missing: Linux keeps no such record; sort by % GPU instead |
| View > Filter Processes, Inspect Process ⌘I, Quit Process ⌥⌘Q, Send Signal to Process, Show Deltas for Process ⌥⌘J, Clear CPU History ⌘K | the same |
| View > Sample Process, Run Spindump, Run System Diagnostics, and the same three behind the toolbar's button (G) | Sample Process ⌥⌘S: three seconds, per thread and in words, from /proc; call stacks through eu-stack where the system allows that without root (Arch doesn't). The other two are reports of Apple's tools and missing. The toolbar button has the filters, Inspect, Sample, Quit and Send Signal |
| View > Enter Full Screen | missing in the menu |
| Window > Activity Monitor ⌘1, CPU Usage ⌘2, CPU History ⌘3, GPU History ⌘4, Keep CPU Windows on Top | the same |
| File, Edit | no source shows them open. Ours: Close Window; the usual text commands, Copy of the selected rows, Find |
| Dock tile: a menu with Monitors and Dock Icon; histories in the tile | the same |
| Cache tab | only with Content Caching, which Shelf has not |

## 6. Other windows

| window | macOS | ours |
|---|---|---|
| Quit (V) | "Are you sure you want to quit this process?" with Quit, Force Quit, Cancel | the same, as before |
| info window (V, O) | name (pid); parent, group, % CPU, user; Memory, Statistics, Open Files and Ports; Sample, Quit | the same; Kind and the command line are more. Sizes est. |
| CPU Usage (O, est.) | a bar of blue segments per core | 30 x 90 pt each, 16 in a row |
| CPU History (O, est.) | black panel per core, squares, red system, green user, two columns | the same; "Efficiency" and "Performance" where Linux names them |
| GPU History (O, est.) | one black panel per card, its load | load where the driver tells, and memory; on nouveau memory only, and it says so |
| all three | stay above other windows when that is ticked | through KWin's scripting; on another desktop nothing happens |

## 7. What is left, in one place

| difference | why |
|---|---|
| no Idle Wake Ups, Ports, 12 hr Power, App Nap; no numbers for energy | no honest source on Linux |
| a dash for the GPU on this PC | nouveau reports nothing per process |
| network per interface | no counter per process |
| a dash as Kind, no Bytes for other users' processes | the kernel refuses without root |
| the name column is 117 pt wider at 960 pt | it has the room of Idle Wake Ups |
| memory pressure is Shelf's own formula | Apple's isn't public |
| thin scroll bar without a track | the owner's wish |
| separators #E5E5E5 instead of #EBEBEB, "Disk" 1 pt further left | too small to see |
| toolbar button's menu, Spindump and System Diagnostics | see 5 |
| dark colours | no picture of it exists to measure |
| brick and generic icon | Shelf's own art |
