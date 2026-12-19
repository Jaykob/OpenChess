# 3D print modifications

These OpenSCAD files modify parts of the [OpenChess Plastic PCB model](https://makerworld.com/en/models/1953392-openchess-plastic-pcb)
for the battery build described in [../WIRING.md](../WIRING.md). The original meshes are not included: export them from
the MakerWorld 3MF in their original object coordinates and pass the path with `-D`.

| File | Part | Changes |
|---|---|---|
| `bottom_cover_mods.scad` | BottomCover | PCB recess enlarged to 75 × 95 mm (for a 7 × 9 cm perfboard), LiPo frame (5360105), engraved "USB" marker |
| `name_inlay.scad` | Board (border) | name as a flush two-colour inlay on the outer wall of a player side (OrcaSlicer modifier) |

```sh
openscad -D 'cover="BottomCover.stl"' -o BottomCover_mod.stl bottom_cover_mods.scad
```

**Orientation**
- The engraved arrow on the inside of the cover points to the wall with the USB-C cutout.
- The battery then sits along the wall next to the charger-module corner.
- In Orca, use "Replace with STL" on the original BottomCover. It keeps the print orientation (plate on the bed, clips and frame pointing up).

**Name inlay** (`name_inlay.scad`)

```sh
openscad -o name_inlay_modifier.stl -D 'name="YOUR NAME"' name_inlay.scad
```

- **Which wall:** the checker pattern allows only the two walls perpendicular to the USB-C wall as player sides, because each player needs a light square in the right-hand corner. With `side = -1` (default), the name goes on the player wall that has the USB-C side to the player's right.
- **In Orca:**
  1. Right-click the Board object → *Add modifier* → *Load…* and choose the STL.
  2. Set its position (object coordinates) to x = -121.2, y = -0.5, z = 0. These are the centre values the script prints; check them with your own name.
  3. Set the modifier's filament to black, the one the original uses for the RingMask (extruder 3). The dark squares themselves need grey (the original uses #8E9089): black blocks the LED light, and coloured filament distorts the LED colours.
- **2x2 test board:** run the script with `-D HALF=31.5` and a short text, then place the modifier at x = -31.2 on the "Board 2x2" object. That tests the inlay on a small print first.
- **Result:** the letters are 0.8 mm deep and flush with the wall. The text reads correctly once the board is turned over; in the print orientation it appears upside down.
- **Tool changes:** the wall prints vertically, so every layer of the text height (about 6 mm, 30 layers) needs two extra tool changes. Use the prime tower and ooze prevention so the parked nozzle does not leave dark specks on the white wall.

**Still to come** (waiting for real part dimensions):
- border cutouts for USB-C and the KCD11 switch
- LED windows
- flexure button for the charger module
- module holder with light guide
