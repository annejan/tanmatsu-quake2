# Quake II for Tanmatsu

Quake II (1997) on the [Tanmatsu](https://tanmatsu.cloud) and the Konsool,
the ESP32-P4 badges of badge.team: the software renderer at 320x240, scaled
by 2 to 640x480 on the 800x480 panel, with sound and the CD music.

The engine is alexkid77's
[ESP32_QUAKE2](https://github.com/alexkid77/ESP32_QUAKE2) (id Software's
Quake II as [quake2generic](https://github.com/ozkl/quake2generic), with
work for the ESP32-P4), as an unchanged git submodule. This repository adds
the badge's platform layer in `components/quake2/port/`, most of it from
[tanmatsu-quake](https://github.com/annejan/tanmatsu-quake).

Status: plays on the Tanmatsu, with sound effects and music, at 20 to 33
frames a second (median 24). A level takes about 17 s to load. Version 0.3.0
adds the USB gamepad (`CHANGELOG.md`).

## Game data

Bring your own: the app has no game data. On the SD card, in the folder
`/quake2`:

| Path | What |
|---|---|
| `baseq2/pak0.pak`, `pak1.pak`, `pak2.pak` | Quake II (GOG, Steam or the CD) |
| `xatrix/pak0.pak` | The Reckoning, the first mission pack, optional |
| `rogue/pak0.pak` | Ground Zero, the second mission pack, optional |
| `music/track02.ogg` to `track21.ogg` | The music, optional: 02 to 11 for Quake II, 12 to 21 for the mission packs |

The GOG installer is an Inno Setup file. Take the game data out with
innoextract:

```
innoextract -I app/baseq2 -I app/xatrix -I app/rogue -I app/music setup_quake2_quad_damage_2.0.0.3.exe
```

The music streams from the card. Re-encode the tracks with ffmpeg as
22050 Hz Ogg Vorbis, which is what was tested (1 MB each):

```
tools/music.sh app/music /path/to/card/quake2/music
```

With a mission pack on the card, the app asks which game to start. The
game code of both packs is in the app: Yamagi Quake II's
([xatrix](https://github.com/yquake2/xatrix),
[rogue](https://github.com/yquake2/rogue)), as unchanged submodules. The
packs play the GOG release's tracks 12 to 21, as Yamagi Quake II does.

## Keys, gamepad and mouse

A USB keyboard, a USB mouse and a USB gamepad in the USB-A port work, also
when you plug them in during the game. Each part of the game works with the
badge's keys alone and with the gamepad alone.

| | Badge or USB keyboard | USB gamepad | USB mouse |
|---|---|---|---|
| Walk | Arrow up, down | Left stick | Wheel button forward |
| Step aside | `,` and `.`, or right space (Alt) with an arrow | Left stick | Right button with a move |
| Turn, look | Arrow left, right; Fn + up, down | Right stick | Move |
| Centre the view | Fn + right (End) | R3 | |
| Fire | Left space (Ctrl) | R2 | Left button |
| Jump, swim up | Middle space | A or L2 | |
| Crouch, swim down | `c` | B | |
| Run | Shift | Push the stick to its end | |
| Next weapon, weapon before | `/` | R1, L1 | |
| One weapon | `1` to `0` | Up rocket launcher, down super shotgun | |
| Inventory | Tab | Y | |
| Choose an item | `[` and `]` | Left, right; in the inventory up, down | |
| Use the item | Enter | X; in the inventory A too | |
| Field computer: the orders | F1 | Back | |
| Menu; close the inventory | Esc | Start; B closes the inventory | |
| In a menu: choose, change | Arrow keys | D-pad or left stick | |
| In a menu: yes | Enter, `y` at "Quit?" | A | |
| In a menu: back, no | Esc, `n` at "Quit?" | B | |
| In a menu: clear a key | Backspace | X | |

The gamepad's names are those of an Xbox pad: A is the lowest of the four
buttons. Every key and button can be changed in **options**, **customize
controls**; the game calls the pad's buttons JOY1 to JOY4 and AUX1 to AUX11
there. Your settings of an older version stay as they are: the gamepad's
buttons are added when a gamepad is there for the first time. **invert mouse**
is for the right stick too, and **use joystick** does nothing.

Only on the badge:

| Key | What |
|---|---|
| Fn + F1 to F6 | F7 to F12 |
| Fn + F | Frame rate on or off |
| Backquote | Console |
| Volume keys | Speaker volume; the game starts at the volume of the launcher |
| Power button | Save the settings and go back to the launcher |

## Building

```
make build DEVICE=tanmatsu           # debug build: log in /quake2/log.txt
make build DEVICE=tanmatsu RELEASE=1 # release build
make install DEVICE=tanmatsu         # upload over badgelink
make run DEVICE=tanmatsu
```

Get the submodules first: `git submodule update --init --recursive`. The app
is built with ESP-IDF v6.1.1.

After a crash, or when the game hangs for a minute, the next start writes
`/quake2/crash.txt` on the card. Please add it to a bug report.

`tools/host/run.sh` builds the game for a PC and plays a script with a
made-up gamepad; a debug build on the badge plays the same scripts from
`/quake2/autorun.txt`. `components/quake2/port/autorun.h` has the commands.

## Licence

The engine is under the GPL version 2 (id Software's files: version 2 or
later). The port is under the GPL version 2 or later. The app as a whole is
under the GPL version 2. See `LICENSE` and `REUSE.toml`. Quake II is a
trademark of id Software; this is not an official product.
