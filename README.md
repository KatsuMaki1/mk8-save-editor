# MK8 Save Editor (Wii U)

Aroma homebrew that edits your Mario Kart 8 save (`userdata.dat`) on the console. The interface is in French.

- Race and battle points, coins, wins, losses and other stats
- Trophies and stars for every cup and engine class
- Characters, vehicles, tires, gliders, cups and stamps (or unlock everything at once)
- Time trial records, play counts, raw bytes

**Status:** tested on PC and in Cemu, not yet on a real Wii U. The old save is copied to the SD card before every write.

## Install

Copy `MK8SaveEditor.wuhb` from the [latest release](../../releases/latest) to `sd:/wiiu/apps/`, then start it from the Wii U Menu.
Backups are in `sd:/wiiu/apps/mk8-save-editor/backups/` and can be loaded back from the "Copies" tab.

## Limits

- VR and BR stop at 99999: above that, the game rejects the whole save.
- DLC content cannot be unlocked, for the same reason.
- Changing a record does not create a ghost.

## Build

- Wii U (devkitPPC, wut, libmocha and SDL2 from msys64): `sh tools/build_wiiu.sh`
- PC test version: `sh tools/build_pc.sh` (needs your own saves in `samples/80000001.dat` and `samples/80000002.dat`)
- Icons and name tables: `python tools/make_data.py <game update content folder>`
- Save format and the game's own checks: `src/save.h`

## Credits

Icons: [Super Mario Wiki](https://www.mariowiki.com/Mario_Kart_8). Some unlock offsets were checked against [MK8SE](https://github.com/petlyh/MK8SE). Font: DejaVu Sans.
Mario Kart 8 and its images are © Nintendo. Not affiliated with Nintendo.
