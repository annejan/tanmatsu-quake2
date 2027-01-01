# Changelog

## 0.3.0

- A USB gamepad plays the game: the left stick walks, the right stick looks, R2 fires, and all menus, the
  inventory and the list of games work with it. The table is in `README.md`. Settings of an older version stay as they are, and the gamepad's
  buttons are added to them. It was not tried in the mission packs yet.
- The sound starts at the volume that you set in the launcher. The volume keys change it until you leave the game, as before.
- A game that hangs for a minute goes back to the launcher. The next start writes what is known about that, or about a crash, to
  `/quake2/crash.txt`.
- The buffers of the SD card are in the large memory, which prevents read errors (0x106) on some starts.
- The app uses the common code of the badge's ports (`port-kit`) for USB and for the crash report, and is built with ESP-IDF v6.1.1.

## 0.2.1

- Saved games in the mission packs are complete: the app can have more files open on the card.

## 0.2.0

- The mission packs The Reckoning and Ground Zero.

## 0.1.0

- The first version: Quake II with sound and CD music; keyboard and USB mouse.
