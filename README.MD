ASMOS - x86 Operating System
=============================================================================

Version 4.1.5

A 32-bit x86 OS for the 386 era, written from scratch in assembly and C. No
external kernel libraries. It looks and feels like a desktop from around
1990 (Windows 3.1 / Mac System 6) and runs on a 386SX with 2 MB of RAM.

It is tested in 86Box (386SX-16, 486, Pentium, Pentium II machines), QEMU
and Bochs. Real hardware: not confirmed yet (I don't have any PCs from that
era, but I'm sure it'll run just fine because it works in 86Box).

[>>> CLICK HERE FOR MY HONEST MESSAGE ABOUT THIS PROJECT <<<](#message-from-me)

![The desktop: FileF, TEditor, Calculator and Clock](resources/desktop.png)

Contents
-----------------------------------------------------------------------------

- [Features](#features)
- [Screenshots](#screenshots)
- [Hardware requirements](#hardware-requirements)
- [Build and run](#build-and-run)
- [Installing on a hard disk](#installing-on-a-hard-disk)
- [Using ASMOS](#using-asmos)
- [Troubleshooting](#troubleshooting)
- [Known limitations](#known-limitations)
- [Known bugs](#known-bugs)
- [How it boots](#how-it-boots)
- [Memory map](#memory-map)
- [Inside the kernel](#inside-the-kernel)
- [Development notes](#development-notes)
- [Source tree](#source-tree)
- [Message from me](#message-from-me)

Features
=============================================================================

- **Desktop**: overlapping windows, a menu bar, desktop icons, a Trash, an
  Apps menu built from the /APPS folder, and a busy hourglass. Alt+Tab and
  Alt+Shift+Tab switch windows.
- **Four screen sizes, 16 or 256 colours**: 320x200, 640x400, 640x480 and
  800x600, each in 16 colours (planar VGA; 800x600 needs SVGA) or 256
  (Mode 13h at 320x200; above that a VESA video card, with a linear frame
  buffer or a 64 KB window it moves). Only what the machine and its card
  can take is offered (see below). Settings > System > "Large display: 2x"
  draws everything twice the size from 640x400 up (800x600 then looks like
  400x300, sharp and chunky).
- **Files**: FAT12 floppies and FAT16 hard disks (up to 2 GB a volume),
  long names up to 63 characters, up to 4 IDE hard disks and 2 floppy
  drives. Every FAT partition (primary or a logical drive) is a volume:
  HDA, HDB... up to HDH. New names
  are made of letters, digits, the dot and `- _ # $ % & + = @ ! ~ ( ) [ ]
{ }` (no spaces); names already on a disk keep what they have.
- **CD-ROM** (read only): an ATAPI CD drive on IDE shows a disc icon with
  the disc's name, as /CD0. ISO 9660 with Joliet long names. Apps on the
  disc show up under Apps > CDROM while it is in, and go away when it is
  taken out. Right-click the icon to eject.
- **Audio CDs**: show as /CD0 with `Track01.cda`, `Track02.cda`... (as in
  Windows 95). Audio Player plays them from the drive (the CD button or C:
  the whole disc into the list): play, pause, seek, next, repeat.
- **Help**: a folder of pages for each app in /HELP, read in the Help app
  (Apps > Help). An app with pages gets Help > View Help, which opens its
  own. Apps bring their pages inside the .APP and add them the first time
  they run; deleted pages come back only when the app is installed again.
- **Characters**: the fonts have every character of three code pages:
  Western (Windows-1252), Central European (Windows-1250: ă â î ş ţ ő ł...)
  and DOS (437: box drawing, blocks, Greek). Settings > Display >
  Characters picks the one in use. Character Map shows them all; Alt and a
  code on the number pad types one anywhere (Alt+0233).
- **Users**: up to 8, each with their own desktop, wallpaper, colours,
  mouse, volume, screen saver, clock look and app settings; a password
  (optional) and a small picture on the login screen. Action > Log Off...
  and Sleep (the screen saver, then your password). Administrators also
  change the screen, Start in the GUI, memory protection, the maths chip
  and Large display. Settings > System > Users... (see the limits: not
  security).
- **Animations** (Settings > Display > Speed): windows zoom, the login
  box zooms in and out, Log Off dissolves the desktop into the login
  screen, Shut Down and Restart fade to black (Shut Down ends like a
  monitor switched off). Off: none of it.
- **Clock**: 24 or 12 hours (AM/PM) and the date's order (28/11/2026,
  11/28/2026, 2026-11-28), in Settings > Clock.
- **Mouse**: a PS/2 or serial (COM) mouse. Settings > Devices, double-click
  the mouse: the pointer's speed, the double-click speed (with a box to
  try it on) and the buttons swapped for the left hand.
- **Joystick**: a stick on the game port (the 15-pin one, 201h): up to 4
  axes and 4 buttons. Settings > Devices lists what is plugged in;
  double-click the joystick to calibrate it (centre, then every edge), set
  the dead zone and reverse axes. Apps read it through the API (see
  docs/DYNAMIC_APPS.md). QEMU and Bochs have no game port; 86Box does
  (Settings > Input devices > Joystick).
- **Floppies**: a disk read shows on the desktop. Taking it out is noticed
  by itself (its icon goes); to read one put in, open its drive in FileF's
  Drives. Eject writes what is waiting first.
- **ZIP archives**: compress files and folders, extract archives (Edit menu
  and right-click).
- **Installer**: a 1.44 MB setup floppy installs ASMOS on any FAT volume
  of any IDE disk (or on a whole disk it erases), or updates an installed
  one. The kernel is the hidden file `SYSTEM\KERNEL.SYS`.
- **Disk Manager**: the disks, their partitions and volumes; Copy Disk
  (floppy, whole hard disk or .IMG image, sector by sector, with disk
  swaps for one floppy drive); ScanDisk (checks a volume without writing,
  fixes only when asked; surface scan).
- **App memory protection**: each .APP runs in its own address space (386
  paging). A crashing app is closed and the rest keeps running.
- **Sound**: Sound Blaster 16 (WAV), OPL2 FM (MIDI), the PC speaker.
- **Network**: NE2000 (ISA, or PCI clones), IPv4 from DHCP or typed in,
  TCP that resends what is lost, ping, DNS, a Gopher browser, a web
  browser (World View: web pages, gopher:// and ftp:// servers,
  downloads). An FTP server's folder as a drive (/NET0), and an FTP
  server for the disks.
- **Printing**: parallel port, plain text, Epson ESC/P or HP PCL, with a
  print queue.
- **Shell**: a command line with a built-in x86 assembler.
- **Power**: Shut Down waits for the disks to stop and saves the settings.
  Machines with APM switch themselves off.
- **No FPU needed**: an x87 emulator steps in when there is no 387.

Screenshots
=============================================================================

The boot screen is from 86Box; the rest are from the test simulator
(tests/sim), at 640x400, and those taken at 320x200 are shown twice the
size.

![Boot sequence with diagnostics](resources/boot.png)

The same desktop at 320x200, for slow machines:

![The desktop at 320x200](resources/desktop-320.png)

Logging on
-----------------------------------------------------------------------------

The login screen, with the user's picture. One user without a password:
no login screen at all.

![The login screen](resources/login.png)

Users (Settings > System > Users...). Bob isn't an administrator, so the
start-up settings behind are greyed out for him:

![Users](resources/users.png)

The desktop
-----------------------------------------------------------------------------

The Apps menu. Each folder in /APPS is a group:

![The Apps menu](resources/apps-menu.png)

Alt+Tab:

![The Alt+Tab switcher](resources/alt-tab.png)

A minimized window with a long title shows its app's name; resting the
mouse on it shows the whole title:

![The taskbar](resources/taskbar.png)

Settings > Clock: 12 or 24 hours, and the date's order:

![Settings: the clock](resources/clock.png)

Settings > Display > Edit Pattern. An 8x8 editor for the desktop pattern:

![The desktop pattern editor](resources/pattern-editor.png)

Or a picture on the desktop: Settings > Display > Pattern: Picture (a BMP,
JPEG or GIF; centred, tiled or stretched), or right-click a picture in
FileF > Set as Wallpaper.

Settings > Devices > Mouse:

![Mouse settings](resources/mouse.png)

Right-click a folder > Compress...:

![The Compress dialog](resources/compress.png)

Apps
-----------------------------------------------------------------------------

World View on FrogFind, the search engine for old computers:

![World View](resources/worldview.png)

World View in Gopherspace, and its bookmarks:

![World View: Gopher](resources/worldview-gopher.png)

![World View: bookmarks](resources/worldview-bookmarks.png)

Picture Viewer, a 24-bit BMP shown in 256 colours:

![Picture Viewer](resources/picview.png)

ASMDraw:

![ASMDraw](resources/asmdraw.png)

Solitaire:

![Solitaire](resources/solitaire.png)

Character Map:

![Character Map](resources/charmap.png)

ASMTerm, the shell in a window:

![ASMTerm](resources/asmterm.png)

Monitor (Ctrl+Alt+Del): the running apps, End Task, memory and CPU:

![Monitor](resources/monitor.png)

Setup
-----------------------------------------------------------------------------

Choosing what to do with the disk:

![Setup: the disk page](resources/setup-disk.png)

What you want on it, how much of ASMOS, and your user:

![Setup: what you want](resources/setup-parts.png)

![Setup: how much](resources/setup-size.png)

![Setup: your user](resources/setup-user.png)

![Setup: finished](resources/setup-done.png)

Shutting down:

![Shutting down](resources/shutdown.png)

Hardware requirements
=============================================================================

Minimum:

- 386SX or better. A 387 is optional (emulated).
- 2 MB of RAM (4 MB recommended). RAM above 64 MB is not used.
- VGA
- A 1.44 MB floppy drive (to install), an IDE hard disk (to run from)
- PS/2 or serial mouse, PS/2 or AT keyboard

Optional:

- Sound Blaster 16 or compatible (port 220h-280h), OPL2 / AdLib
- NE2000 network card (ISA at 300h, 280h, 320h, 340h, 360h or 240h; or a
  PCI NE2000 clone like the Realtek RTL8029)
- A printer on LPT1-LPT3
- A BIOS with APM and an ATX power supply, to switch off by itself
- An ATAPI (IDE) CD-ROM drive

Speed: usable on a 386SX-16 at 320x200 with the frame rate at 30. Smooth on
a 486 and up.

Screen sizes, by machine (the boot loader enforces it; Setup and Settings
only offer what fits):

| Machine                                     | Sizes                     |
| ------------------------------------------- | ------------------------- |
| under 3 MB of RAM                           | 320x200                   |
| a 386, 3 MB or more                         | 320x200, 640x400, 640x480 |
| a 486 or better, 3 MB                       | 320x200, 640x400, 640x480 |
| a 486 or better, 4 MB or more, an SVGA card | all, and 800x600          |

The bigger screens need two frames' worth of memory (600 KB at 640x480,
940 KB at 800x600), and 800x600 has 2.3 times the pixels of 640x400: too
much for a 386. 800x600 in 16 colours also needs an SVGA card with that mode
in its BIOS (VESA mode 102h or mode 6Ah: nearly all of them).

Colours: 320x200 has 16 or 256 on any VGA card. Bigger sizes in 256 colours
need a VESA BIOS (VBE) with an 8-bit mode of that size: 100h (640x400),
101h (640x480), 103h (800x600), or the card's own numbers from its mode
list (VBE 2). A linear frame buffer is used where the card has one; else
the 64 KB window at A000h, moved through the BIOS. Settings > Display has a
size list and a colours list; the colours list shows only what that size
has here, and its tooltip says why not.

If the chosen mode doesn't work, ASMOS starts in the same colours at a
smaller size (or 16 colours at the same size, if the card refuses the
256-colour mode), and the boot log's "Graphics" lines say why.

Memory: the kernel (code, data, its stack) takes just under 1 MB, the screen
two frames (the one being drawn and the last one sent: 125 KB at 320x200,
500 KB at 640x400, 940 KB at 800x600), and the rest is free for windows,
files and the apps. The 384 KB between 640 KB and 1 MB is video memory and
the BIOS: not usable, and not counted as used. About OS, Monitor and the
shell's `mem` show the parts.

Build and run
=============================================================================

You need: i686-elf-gcc, nasm, python3, make. QEMU, Bochs or 86Box to run.

```
make              build kernel.bin, os_image.bin (hard disk), setup.img (floppy)
make HDD_MB=200   the hard disk image in another size (up to 2 GB; default 64)
make qemu         run the hard disk image in QEMU
make qemu-fdd     the same, with the setup floppy in drive A:
make qemu-cd      the same, with a CD of the bundled apps (cd.iso) in the
                  CD drive; make qemu-cd CD_ISO=my.iso for another disc
make qemu-setup   run Setup on a new, empty 100 MB disk
make bochs        run in Bochs
make boottest     boot both images in an emulated BIOS, many kinds (see below)
make clean        delete what the build made
```

What `make` builds (tools/mkdisk.py):

- `os_image.bin`: a hard disk with ASMOS installed. The MBR, one FAT16
  partition at sector 63, `SYSTEM\KERNEL.SYS` and /APPS. It is made new on
  every build.
- `setup.img`: the 1.44 MB setup floppy. Booting it starts ASMOS from the
  floppy, straight into Setup.

86Box: attach `os_image.bin` as an IDE hard disk (or `setup.img` as a 1.44
MB floppy) and, in the BIOS setup, run **IDE HDD Auto Detection** for the
disk. See [Troubleshooting](#troubleshooting).

To write the image to a real disk (be careful!):

```
dd if=os_image.bin of=/dev/sdX bs=512
```

Installing on a hard disk
=============================================================================

The full walk-through: [docs/BOOT_AND_SETUP.md](docs/BOOT_AND_SETUP.md).

1. Make the setup floppy (`make`, then `setup.img`) and boot from it.
2. Setup starts by itself. Press Continue.
3. Pick where: a FAT volume (HDA first) or a whole hard disk.
4. Choose what to do with it:
    - **Format this volume**: that partition only is made empty; the
      rest of the disk stays. A logical drive can hold ASMOS's files but
      can't start it (the BIOS starts primary partitions).
    - **Erase the whole disk, then install**: a new partition (FAT16, up
      to 2 GB). Everything on the disk is lost.
    - **Keep the files on it: install over them**: updates an ASMOS disk.
      The boot code, `SYSTEM\KERNEL.SYS` and the bundled apps are replaced.
      Your settings (ASMOS.CFG), desktop and documents stay. Shortcuts you
      deleted from /APPS come back; apps no longer bundled are not removed.
      The apps start ticked as they are on the disk.
    - Choose the screen mode (only the ones this machine can take are
      listed).
5. What you want on it: the network (off: World View is left out and the
   network isn't started, so more memory is free), pictures and sound
   (Picture Viewer, Audio Player), games.
6. How much: **Minimal** (the built-in apps, Clock, Calculator),
   **Medium** (and Calendar, ASMDraw, ClipView, Picture Viewer, Puzzle,
   Minesweeper), **Full** (every app), or **Custom** (tick each app).
   Within what you said yes to in step 5.
7. Sound (on or off, the start-up chime) and the printer (its kind, its
   port).
8. Your user: a name (the administrator) and a password, or none (then
   ASMOS starts without asking). Not asked when updating a disk that has
   users.
9. Install. Take the floppy out and press Restart.

To add or take out apps later, start the computer from the setup floppy
again: when the hard disk has ASMOS, Setup asks first whether to change
its apps (tick to add, untick to take out; your own files are never
touched; the network on or off) or to install.

On the setup floppy ASMOS runs "live": settings are not saved, and Setup is
in the Apps menu. On an installed disk it isn't (`app run Setup` in ASMTerm
still starts it).

The shell can also do it: `sys hda` makes a FAT disk start ASMOS (boot code
and kernel, files kept).

Using ASMOS
=============================================================================

Keys:

```
Alt+Tab / Alt+Shift+Tab        switch windows (Esc while held: stay)
Ctrl+Q                         close the window (asks to save)
Ctrl+Shift+Q, Win+Shift+Q      end the app at once (no questions)
Ctrl+Alt+Del, Ctrl+Shift+Esc   Monitor: running apps, End Task
```

Ctrl+Shift+Q and Ctrl+Alt+Del also work while an app is stuck (the
hourglass is showing).

The bundled apps:

| App                                                                 | What it does                                              |
| ------------------------------------------------------------------- | --------------------------------------------------------- |
| FileF                                                               | file manager: copy, move, delete, rename, properties, zip |
| TEditor                                                             | text editor                                               |
| Settings                                                            | Display, Sound, Clock, Network, Printers, Devices, System |
| ASMTerm                                                             | the shell in a window                                     |
| Monitor                                                             | running apps, End Task, memory, CPU                       |
| Print Queue                                                         | the printer's jobs (from Settings > Printers)             |
| Joystick                                                            | calibrate the game port's stick (Settings > Devices)      |
| Mouse                                                               | pointer and double-click speed (Settings > Devices)       |
| Users                                                               | who logs on, passwords, pictures (Settings > System)      |
| ASMDraw                                                             | paint: 11 tools, selection, .PIC and .BMP, 24 colours     |
| Help                                                                | the help pages of every app                               |
| Character Map                                                       | every character of the code page, to copy                 |
| ClipView                                                            | the scrapbook: the last 20 texts and pictures copied      |
| Calculator                                                          | Standard, Scientific and Programmer (hex, bin, bit ops)   |
| Calendar (with notes), Clock (text or classic, alarm)               | accessories                                               |
| Audio Player                                                        | WAV and MIDI files, audio CDs                             |
| HexView                                                             | files in hex                                              |
| Disk Manager                                                        | disks and partitions, Format, Copy Disk, ScanDisk         |
| Picture Viewer                                                      | BMP, GIF, JPEG and .PIC pictures, in 256 or 16 colours    |
| World View                                                          | a web browser: HTTP, gopher, FTP, bookmarks, downloads    |
| Puzzle, Minesweeper, Sudoku, Solitaire (Klondike, Spider, FreeCell) | games                                                     |

The first group is built into the kernel. The rest are .APP files in /APPS,
loaded from disk when you start them. Setup is an .APP too, on the setup
floppy (SETUP\SETUP.APP); the kernel starts it from there.

The shell (ASMTerm, or the text shell when the desktop is off). `help`
lists the topics:

```
files     pwd cd ls mkdir rmdir cat find touch write cp mv rm format sys
time      date time cal
info      sysinfo mem df lspci
network   ping gopher netconf dhcp ftp
devices   play lpt joy print
programs  asm (assemble .ASM to .BIN), run (a .BIN), app run|scan|list|unload
shell     help clear echo history tee gui exit shutdown reboot
```

Settings are saved in `ASMOS.CFG` on the boot disk: when you press Save in
Settings, and at Shut Down / Restart.

Troubleshooting
=============================================================================

**"SYSTEM\KERNEL.SYS is missing."** at boot, with a line like
`(SYSTEM     : last sector 000000A1, LBA 1, its first entry '...........')`

The BIOS read the disk at different places than where ASMOS wrote it. When
the first entry is dots (empty), the files are there, but the BIOS uses a
drive geometry that doesn't match the disk.

1. Go into the BIOS setup.
2. Run **IDE HDD Auto Detection** and accept it, or set the drive type to
   Auto.
3. Set the mode to **LBA** if offered (NORMAL with the detected geometry
   also works).
4. Save and restart. No reinstall is needed.

In 86Box each machine type keeps its own BIOS settings: a disk that boots on
one machine can show this on another until you run the detection there.

If the first entry is a real name (like `ASMOS`), the reads are right and
the file is really missing: boot the setup floppy and install with "Keep
the files on it".

The line, part by part: the name being looked for, the last disk sector
read, whether the BIOS's extended read was used (LBA 1) or the older one (LBA
0), and the first name in that sector.

**"SYSTEM\KERNEL.SYS is damaged."**: the file is cut short or its chain on
the disk is broken. Boot the setup floppy and install with "Keep the files
on it".

**"Disk error."**: the BIOS failed to read 3 times, also one sector at a
time. Check the drive type in the BIOS setup (run IDE HDD Auto Detection).
For a floppy: try another disk, or make the floppy again.

**"No active partition"**, **"Partition not bootable"**, **"Not an ASMOS
disk"**: the disk has no ASMOS on it, or another system's boot code. Install
with Setup (Erase), or run `sys hda` from the shell to add the ASMOS boot
code and keep the files.

**"Keep the files on it" is greyed out**: the volume has no room for the
ASMOS loader (it was made by DOS FORMAT, with 1 reserved sector). Choose
Erase.

**An app hangs** (the hourglass stays): press Ctrl+Shift+Q to end it, or
Ctrl+Alt+Del to open Monitor and End Task. The rest of the system keeps
running.

![The hourglass while an app is busy](resources/busy.png)

**An app crashed** (a message says it was closed): with app memory
protection on, only that app is closed. Report the message.

**Slow, the mouse lags** (386 machines):

- Settings > Display > Speed...: set the frame rate to 30 (helps the most),
  move windows as a frame only, turn off the clock's seconds, the blinking
  text cursor and tooltips.
- Use 320x200 (chosen in Setup or Settings).
- Settings > System > "No app memory protection" (restart): a bit faster, but
  a crashing app can take the system down.

**The mouse doesn't move**: the boot log (the "Mouse" line) says what was
found. PS/2 and serial mice (COM1/COM2) are supported. In 86Box, check the
mouse type in the machine settings.

**It doesn't switch off**: look at the "Power" line in the boot log.

- "no APM (switch off by hand)": the BIOS has no APM (most 386 and early 486
  boards), so turn it off yourself when it says so.
- "APM 1.x" but it still doesn't switch off: enable Power Management in the
  BIOS setup. Boards with an AT power supply can't switch themselves off at
  all.

**No sound**: the boot log shows "Sound Blaster" and "OPL2 FM synth". The SB16
is looked for at 220h-280h. Check that sound is on in Settings > Sound.

**No network**: the "NE2000 card" lines in the boot log. The address comes
from DHCP (Settings > Network shows what it got; `dhcp` in the shell). On
a network without a DHCP server, untick it and type the address, gateway
and DNS in.

**FTP**: `ftp mount <host> [port] [user] [password]` (or FileF's Drive >
Connect to Server) makes a server's folder the drive /NET0; `ftp umount`
ends it. `ftp startsrv [port] [-r] [-p password]` serves the disks to
other machines (`/` lists the drives, `/HDA/GAMES` is /GAMES; any user
name; `-r` read only); `ftp stopsrv` stops it. Passive and active mode
both work. Under QEMU's user networking, `make qemu FTP=1` forwards the
server's port and its data ports (50000-50009): the host reaches it at
`ftp://localhost:2121` (clients that take the address in the PASV reply
need to use the server's own instead, as most do by themselves; EPSV has
none). 86Box: with SLiRP the same ports need forwarding; a bridged (pcap)
network needs nothing.

**A floppy put in doesn't show up**: open FileF and double-click FDD0 in
Drives (the empty drive is listed there).
ASMOS doesn't look at an empty drive by itself: that would move the head
(a click every few seconds). Taking a disk out is noticed without a sound.
If ASMOS says the disk was taken out before everything was written, put
it back and save again. Use Eject before taking a disk out.

**The CD-ROM drive isn't found**: the boot log has a "CD-ROM" line with the
drive's model, or "none". Only ATAPI drives on the IDE cables are used (not
SCSI, not drives on a sound card's own port). In 86Box, add the CD drive in
Settings > Storage devices on an IDE channel, as ATAPI.

**The disc doesn't show up**: a new disc is looked for every half second,
after the drive has spun it up (a few seconds). It must be ISO 9660 (data
CD) or an audio CD. Other file systems (UDF only, HFS) are not read.

**An audio CD plays but there's no sound**: the drive plays it itself and
sends the sound down its audio cable to the sound card's CD input; ASMOS
turns that input up on a Sound Blaster Pro or 16. Check the cable (or use
the drive's headphone socket). In 86Box the CD sound goes to the sound
card by itself: pick a Sound Blaster Pro or 16.

**Accented letters or box lines look wrong**: the code page in use decides
what codes 128-255 are (Settings > Display > Characters). A text written on
DOS wants DOS (437); one from Windows wants Western or Central European.

**Developing apps (the SDK)**: `make sdk` makes `build/sdk/ASMOS-SDK.zip`:
the headers, `libasmos.a` (strings, numbers, and the same calls ASMOS's own
apps use: `ctl_button`, `dlg_message`...), mkapp.py, a Makefile include
and the docs. A developer needs only that, a cross compiler
(i686-elf-gcc) and Python. See docs/SDK.md (its README).

**Making a CD with apps**: `python3 tools/mkiso.py FOLDER disc.iso --label
"My apps"`. .APP files in the disc's root, or in APPS\ and its subfolders,
get shortcuts in Apps > CDROM.

**Settings are not kept**: on the setup floppy (live mode) nothing is saved.
On an installed disk, save in Settings or shut down with Shut Down. Turning
the power off without it loses changes since the last save.

**The screen is garbled or out of range**: some monitors and VGA cards don't
like 640x400 (a tweaked mode), 800x600, or a VESA 256-colour mode. Pick
another in Settings > Display
(or install again with Keep the files and choose there). 640x480 is the
standard VGA mode and works everywhere.

**Everything is too small at 800x600**: Settings > System > "Large display:
2x", then restart. It also makes drawing faster (a quarter of the pixels).

**800x600 isn't offered, or it starts in 640x480**: look at the "Graphics"
lines in the boot log and the Screen tooltip in Settings > Display. It needs
a 486, 4 MB and an SVGA card with that mode. In 86Box, pick an SVGA card
(Tseng ET4000, S3, Cirrus Logic...), not plain VGA.

**256 colours aren't offered above 320x200**: the card needs a VESA BIOS
with an 8-bit mode of that size; the Colours tooltip in Settings > Display
says which part is missing. In 86Box, an S3 Trio or Cirrus Logic GD54xx
card has one; an ET4000 without a VESA driver doesn't. Plain VGA has only
320x200 in 256 colours.

Known limitations
=============================================================================

- **How many**: 64 windows open at once, 96 apps running (64 different
  .APPs in memory), the Apps menu: 24 groups and 128 apps in all (a group
  longer than the screen scrolls), 16 items in an app's own menu. Memory
  usually runs out first: each .APP has its own heap (64 KB unless it asks
  otherwise), each window about 1 KB.
- **No preemptive multitasking.** Apps take turns. One that never returns
  stops the desktop, until the hourglass shows and you end it.
- **Everything runs in ring 0.** App memory protection keeps apps from
  writing outside their own memory, but they are not separate processes.
- **Users are profiles, not security.** A password only keeps others off
  the login screen: any app can read any file (FAT has no owners) and
  USERS.INI holds a weak hash. Each user's desktop, app settings,
  downloads and USER.CFG are in /USERS/<name>, the first user's too
  (/DESKTOP, /PREFS and /DOWNLOADS lead there). Started in the text
  shell, there is no login: the first user's.
- **File systems**: FAT12 and FAT16 only. No FAT32, NTFS or ext2 (those
  partitions are listed and left alone). Volumes of up to 2 GB, at most 8
  (HDA..HDH). Setup's own partition starts at sector 63. No defragmenter.
- **Disks**: IDE/ATA hard disks (PIO, no DMA), up to 4 (primary and
  secondary, master and slave).
  **SATA on an AHCI controller is experimental**: it is for testing only
  until it is known to boot on a real machine. It is being tried on an
  Intel Core i5-6500 (Skylake), the oldest PC I have. Needs BIOS/CSM
  (legacy) boot and the SATA mode set to AHCI; no ATAPI over AHCI. Needs to be
  tried with a spare disk, not one that holds real data. No SCSI or USB.
  Floppies: 160 KB to 2.88 MB (5.25" 160/180/320/360 KB, 1.2 MB and 720 KB;
  3.5" 720 KB, 1.44 MB, 2.88 MB), no DMF or XDF. A floppy put in is read
  when its drive is opened, not by itself; drives without a disk change
  line (some old 5.25" ones) don't notice a disk taken out either.
- **CD-ROM**: read only (no burning), the first ATAPI drive only, data
  discs in ISO 9660 / Joliet (no UDF, no Rock Ridge, no multisession: the
  first session only). Audio CDs play through the drive's audio cable
  only (no digital audio extraction, no copying tracks to WAV). A
  mixed-mode disc (data and music) shows its data only. Long names up to 63 characters
  (longer ones are cut). A disc with more than 512 folders in all: the
  folders past that can't be opened.
- **The disk must be read the same way by the BIOS and by ASMOS**:
  ASMOS writes with the drive's own sector numbers (LBA). A BIOS with a
  wrong drive geometry reads other sectors (see Troubleshooting).
- **Memory**: up to 64 MB used (the BIOS call stage 2 uses).
- **Video**: 320x200x256, 640x400x16, 640x480x16, 800x600x16 (SVGA). No
  256 colours above 320x200, nothing above 800x600, no accelerated drivers.
  The UI uses 16 colours in all of them.
- **Network**: NE2000 only, IPv4 only. Ping, DNS, Gopher, FTP and the web
  over plain HTTP (World View: https:// through a proxy on another
  computer; no scripts, no style sheets; one download at a time). No
  PNG pictures, no progressive JPEGs. No SMB/Windows shares. FTP is plain text: passwords go over
  the wire as they are, as in any FTP. /NET0 writes a file from the start
  or at its end, not in the middle (FTP can't).
- **Keyboard**: US layout only; other characters with Alt + number pad or
  Character Map.
- **Characters**: one code page at a time, 1 byte a character (no Unicode,
  no mixing ş with ╔ in one text). In the small fonts (Small, 4x6) an
  accent is one row of pixels, so a few look alike (ż/ů, č/ő: never on the
  same letter). File names show anything past ASCII as `_`, and printing
  prints it as `?`.
- **ZIP**: no encryption, no ZIP64, no split archives.
- **Switching off**: needs APM and an ATX power supply. Otherwise ASMOS
  says when it is safe to turn the power off.
- **The setup floppy runs ASMOS live**: nothing is saved while running from
  it.
- **Timer**: 1000 Hz. The clock follows the RTC and the time zone setting.

Known bugs
=============================================================================

- **Some BIOS setups can't boot an installed disk** ("SYSTEM\KERNEL.SYS is
  missing.") until the drive is detected again in the BIOS setup. Seen on the
  Biostar M5ATA in 86Box. See Troubleshooting.
- **On a 386SX-16 the desktop can still stutter** at 60 frames a second,
  even though the counter shows 60. Set the frame rate to 30.
- **The planar modes are slower than 320x200** (planar VGA writes), more so
  the bigger they are. 640x400 is a tweaked mode: a few VGA cards or
  monitors may show it wrong.
- **App memory protection costs some speed on a 386** (switching address
  spaces on every app call). It can be turned off in Settings > System.
- **The setup floppy is slow to install from** on real floppy drives (about
  10-20 s at 1.44 MB): the archive is read and unpacked as it goes.
- **Updating with "Keep the files" brings back deleted /APPS shortcuts**, and
  apps no longer bundled stay on the disk.
- **Shut Down saves Settings changes** you didn't press Save for.

How it boots
=============================================================================

The full walk-through: [docs/BOOT_AND_SETUP.md](docs/BOOT_AND_SETUP.md).

MBR (boot/mbr.asm, hard disks only)

- The BIOS loads sector 0 to 0x7C00; the MBR moves itself to 0x0600.
- It finds the active partition and reads its first sector (the VBR) to
  0x7C00.
- INT 13h extended (LBA) reads if the BIOS has them, else CHS with the BIOS
  geometry.

VBR (boot/vbr.asm, the partition's or floppy's first sector)

- The volume's BPB (written by Setup / tools/mkdisk.py), and code.
- It reads stage 2 (the reserved sectors after it) to 0x7E00.

Stage 2 (boot/stage2.asm, 2 KB)

- Extended memory (INT 15h AH=88h): total RAM at 0x0500.
- APM: connects the BIOS's 32-bit interface, for switching off (0x0610).
- A20: the BIOS, then the keyboard controller, then port 92h.
- Reads the FAT12/FAT16 volume and finds `SYSTEM\KERNEL.SYS`.
- Loads it 64 KB at a time and copies each piece to 1 MB in unreal mode
  (no size limit).
- Sets the screen mode: 320x200 (Mode 13h), 640x400 (mode 12h at 400
  lines), 640x480 (mode 12h) or 800x600 (VESA 102h / mode 6Ah), no more than
  the machine allows (a 486 test, the RAM, whether the card took the mode).
- Switches to 32-bit protected mode and jumps to the kernel at 1 MB.

Loader (boot/loader.asm, 32-bit)

- Loads the kernel's own GDT (flat code and data, the APM segments).
- Clears BSS, sets the kernel stack (64 KB at 0x88000), calls kmain().

Kernel (kernel.c)

- Heap (above the kernel; and below 640 KB after the back buffer).
- IDT, PIC, timer (1000 Hz), APM, PS/2 and serial input.
- GPU, file systems (hard disks, floppies), sound, network.
- Shows the boot log (the checks: disks, mouse, ports, power, sound...).
- Starts the desktop, or the text shell.

Memory map
=============================================================================

```
0x00000 - 0x004FF  Real mode IVT / BIOS data
0x00500 - 0x0061F  Boot info from stage 2 (RAM, screen, boot drive, APM)
0x00600 - 0x007FF  MBR (only while it loads the VBR)
0x07C00 - 0x07DFF  VBR
0x07E00 - 0x085FF  Stage 2
0x09000 - 0x095FF  Stage 2: FAT and directory buffers
0x10000 - 0x1FFFF  Stage 2: 64 KB of kernel at a time, copied to 1 MB
0x10000 - ...      Kernel: the back buffer (64 KB at 320x200 up to 469 KB
                   at 800x600), then a small heap
0x88000 - 0x97FFF  Kernel stack (64 KB)
0xA0000 - 0xBFFFF  VGA memory
0xC0000 - 0xFFFFF  BIOS, adapter ROMs
0x100000 -         Kernel code and data, then the heap, then the page
                   pool for apps (up to the top of RAM)
```

Inside the kernel
=============================================================================

Screen and window system (ui/, drivers/gpu.c)

- Everything is drawn into a back buffer. Only rows that changed are sent to
  VGA, compared with a copy of the last frame.
- The mouse pointer is drawn straight onto the screen from the timer
  interrupt, like a hardware cursor, so moving it needs no redraw.
- Widgets: buttons, edit boxes, lists, trees, combo boxes, tabs, scroll
  bars, menus, dialogs (docs/UI_TOOLKIT.md).

Apps (os/, docs/DYNAMIC_APPS.md)

- Built-in apps are part of the kernel. External ones are .APP files in
  /APPS, loaded when started. The system tools (Disk Manager, Setup) are
  .APPs that also use os/appapi.h's app_sys_api_t: the disks, volumes,
  floppies and installing, under the kernel's own names
  (extapps/shim_sys.c). It is for the bundled apps only, not in the SDK.
- Help (os/help.c, apps/help.c): /HELP/<App>/ pages. The built-in apps'
  are in help/ (put on the disk and the setup floppy); an .APP carries its
  own (mkapp.py --help-dir) and they are copied out the first time it
  runs. os_launch_app gives an app with pages Help > View Help.
- Each external app gets its own page tables (lib/vmm.c): it sees the kernel
  read-only and its own memory. A fault closes the app, not the system
  (os/appguard.c).
- The watchdog (os/watchdog.c) shows the hourglass when the main loop is
  stuck, and lets Ctrl+Shift+Q end the app.

Input (drivers/ps2.c, mouse.c, sermouse.c, keyboard.c, joystick.c)

- While the desktop runs, the timer reads the keyboard controller 1000 times
  a second: no mouse bytes lost on slow machines. Keys wait in a queue for
  the main loop.
- Joystick: an axis is a resistor, so the game port gives a time: writing
  to 201h starts a timer per axis and its bit stays high until it runs out.
  The driver measures it with the PIT (the same on any CPU speed) with
  interrupts off for about a millisecond, once a frame, and only when a
  stick answered at start or at Detect. The times are calibrated to -100..100
  (the centre, the two edges and the dead zone are in ASMOS.CFG).

Disks (drivers/ata.c, fdd.c, fs/)

- ATA in PIO mode with LBA (CHS on old drives), several sectors per
  command: READ/WRITE MULTIPLE (16 sectors per data request) where the
  drive has it, a flush per command, not per sector. File reads and writes
  move whole sectors in runs of up to 64 KB, and the FAT's changes during
  one write are written once at its end. Floppies through the floppy
  controller with DMA and a track cache.
- CD-ROM: ATAPI packet commands, polled PIO (drivers/ata.c). fs/iso9660.c
  reads the disc (Joliet first, else the plain ISO names) and shows it to
  the rest of the system like a read-only FAT volume. The desktop checks
  the drive every half second and makes /APPS/CDROM from the disc's apps.
  An audio CD (no file system, audio tracks in its table of contents) is
  shown as Track01.cda... (44-byte RIFF "CDDA" files, Windows' format);
  lib/audio.c plays one with PLAY AUDIO MSF and follows it with READ
  SUB-CHANNEL.
- FAT12/16 with a FAT sector cache. Hard disk writes go to the disk at once;
  floppy writes wait in a track cache for up to half a second (and are
  written out at Shut Down).
- fs/install.c: partitioning, boot code, copying the system (Setup, `sys`).
- Disk Manager (extapps/diskmgr/): diskcopy.c is Copy Disk, scandisk.c
  ScanDisk (the check only reads; the fixes go in an order a power cut
  can't make worse than lost clusters, which the simulator tests at every
  write). The simulator builds these two into the kernel to test them.
- fs/zip.c: deflate and inflate (with a fast table decoder).

Drivers

- GPU: VGA registers, Mode 13h and the planar modes (640x400 to 800x600).
- Fonts: ASCII in fonts/fonts.c (8x8, 4x6) and fonts/font_prop.c (System,
  Small; tools/fontmaker.py). Codes 128-255 in fonts/fonts_ext.c, made by
  tools/mkglyphs.py: accented letters from the font's own letter and a mark,
  box drawing from the cell size, the symbols from tools/glyphart.py; and a
  table per code page from byte to glyph.
- Sound Blaster 16 (DMA), OPL2 FM, PC speaker.
- NE2000 (ISA and PCI), PCI bus scan.
- Parallel and serial ports, printers (text, ESC/P, PCL).
- APM (lib/apm.c): switching off through the BIOS's 32-bit interface.

Development notes
=============================================================================

Code style:

- Minimal-Normal comments (code is readable enough on its own, but in some places I asked to write an explanation)
- Assembly uses AT&T syntax in inline asm, NASM syntax in .asm files
- C99, freestanding (no standard library)
- No goto
- No dynamic memory allocation in performance-critical paths

Testing:

- `make boottest` boots both images in tools/bootemu.py, an x86 + BIOS
  emulator, under many BIOS kinds: LBA and CHS, odd geometries, failing
  reads, BIOSes that change registers they shouldn't, APM. It also checks
  the error messages on broken disks.
- `tests/sim/run.sh` runs the simulator: the kernel's C code built for Linux
  with a fake screen, disks, floppy controller, CD drive and timer, through
  95 scenarios (Setup, files, ZIP, windows, apps, the pointer...). It takes
  about 20 seconds. `tests/sim/run.sh setup zipui` runs only those.
- GitHub Actions does the build, `make boottest` and the simulator on every
  push (.github/workflows/ci.yml).
- Run it in 86Box on old machines (386SX-16 is the slowest tested).

Debugging:

- Use bochs with debugger for step-through
- gdb can attach to QEMU via port 1234 (add -gdb tcp::1234 to qemu command)
- Add debug prints via draw_string() to see what's happening in the gui

Writing apps: see docs/DYNAMIC_APPS.md (external .APP files) and
docs/UI_TOOLKIT.md (windows and widgets).

Source tree
=============================================================================

```
kernel.c     Main kernel entry
linker.ld    Linker script

boot/        Boot code: mbr.asm, vbr.asm, stage2.asm, bootdefs.inc,
             loader.asm, bootcode.asm (the boot sectors inside the kernel)
os/          Core OS: apps, scheduler, app guard, watchdog, errors
interrupts/  IDT setup and interrupt handlers
drivers/     GPU, pointer, sound, NIC, ATA, floppy, PS/2 keyboard/mouse,
             serial mouse, joystick, PC speaker, ports, PCI
fs/          FAT file system, ISO 9660 (CD), floppy mount/eject, formatting,
             ZIP, installer
ui/          Window manager, desktop, widgets, dialogs, cursor, screen saver
shell/       Shell, commands, built-in assembler
apps/        Built-in apps (FileF, TEditor, Settings, Help, Character Map...)
help/        The built-in apps' help pages (and ASMOS's), for /HELP
extapps/     External .APP apps, MANIFEST (what goes in /APPS), help/ (their
             help pages), worldview/ (the web browser: several files)
lib/         Freestanding libs: memory, strings, math, time, graphics,
             paging, APM, FPU emulator
config/      Compile-time and saved settings (ASMOS.CFG)
fonts/       Fonts (fonts_ext.c: codes 128-255, made by tools/mkglyphs.py)
network/     IPv4, TCP, DHCP, DNS, Gopher, FTP client and server
tools/       mkdisk.py (disk images), mkiso.py (CD images), mksdk.py (SDK),
             bootemu.py / boottest.py (boot tests), fontmaker.py and
             mkglyphs.py + glyphart.py (fonts)
docs/        Boot and setup, apps, the UI toolkit, the SDK
```

The makefile builds every .c in those directories automatically.

MESSAGE FROM ME
=============================================================================

Thanks for checking this out! I admit I used AI (60% of all of the code is generated by Claude, Gemini and "borrowed" from some guys on forums), but I checked it thoroughly and searched for fatal bugs. I don't consider this a vibe-coded project. I say it's the work of a human (me) assisted by AI for certain stuff. Could I have written all of this myself? Probably - with a 15% success rate. How much would it have taken me? Well, it's been 10-11 months since I started this project. Without AI, I would probably be stuck writing a working memory allocator and to get to this level, I'd have looked forward to a little over 5 years at this point, provided I did not lose any interest along the way. I also read 'The Little Book about OS Development' by Erik Helin & Adam Renberg, 'The C Programming Language' by Brian Kernighan & Dennis Ritchie, 'PC Assembly Language' by Paul A. Carter and some Linux documentation to actually understand the concept of all of the things in this OS. So, please, if you dislike AI skip it over and don't start hating.
