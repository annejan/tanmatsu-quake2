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
frames a second (median 24). A level takes about 17 s to load.

## Game data

Bring your own: the app has no game data. On the SD card, in the folder
`/quake2`:

| Path | What |
|---|---|
| `baseq2/pak0.pak`, `pak1.pak`, `pak2.pak` | Quake II (GOG, Steam or the CD) |
| `music/track02.ogg` to `track11.ogg` | The music, optional |

The GOG installer is an Inno Setup file. Take the game data out with
innoextract:

```
innoextract -I app/baseq2 -I app/music setup_quake2_quad_damage_2.0.0.3.exe
```

The music streams from the card. Re-encode the tracks with ffmpeg as
22050 Hz Ogg Vorbis, which is what was tested (1 MB each):

```
tools/music.sh app/music /path/to/card/quake2/music
```

The mission packs (The Reckoning, Ground Zero) do not work yet: they need
game code of their own.

## Keys

| Key | In the game |
|---|---|
| Arrow keys | Move and turn |
| Left space | Fire (Ctrl) |
| Middle space | Jump, swim up |
| Right space | Strafe (Alt) |
| Fn + up, down | Look up, down (Page Up, Page Down) |
| Fn + right | Centre the view (End) |
| Fn + F1 to F6 | F7 to F12 |
| Fn + F | Frame rate on or off |
| Backquote | Console |
| Volume keys | Speaker volume |
| Power button | Save the settings and go back to the launcher |

A USB keyboard and a USB mouse in the USB-A port work too. Every key can be
changed in Options, Customize controls.

## Building

```
make build DEVICE=tanmatsu           # debug build: log in /quake2/log.txt
make build DEVICE=tanmatsu RELEASE=1 # release build
make install DEVICE=tanmatsu         # upload over badgelink
make run DEVICE=tanmatsu
```

Get the submodule first: `git submodule update --init --recursive`.

## Licence

The engine is under the GPL version 2 (id Software's files: version 2 or
later). The port is under the GPL version 2 or later. The app as a whole is
under the GPL version 2. See `LICENSE` and `REUSE.toml`. Quake II is a
trademark of id Software; this is not an official product.
