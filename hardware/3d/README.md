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

**Name on the border** (`name_inlay.scad`)

```sh
openscad -o name.stl -D 'name="YOUR NAME"' name_inlay.scad
```

- **Which wall:** the checker pattern allows only the two walls perpendicular to the USB-C wall as player sides, because each player needs a light square in the right-hand corner. With `side = -1` (default), the name goes on the player wall that has the USB-C side to the player's right.
- **Defaults:** 7 mm cap height, 1 mm deep. The wall is about 3 mm thick, so 2 mm remain behind the text.
- **In Orca:** right-click the Board object, then choose one of the two options below. Set the part's position (object coordinates) to x = -121.1, y = 0, z = 0. Adjust y to the centre the script reports for your name.
  - **Engraved (single colour):** *Add negative part → Load…*. No extra tool changes and the print time stays the same. The text shows only through its shadow, but it can be coloured in afterwards, e.g. with a paint pen or wax crayon.
  - **Two-colour inlay:** *Add modifier → Load…*, filament black (the RingMask filament, extruder 3). The letters are flush and high-contrast. The wall prints vertically, so every layer of the text height (about 36 layers) needs two extra tool changes. Use the prime tower and ooze prevention so the parked nozzle leaves no dark specks on the white wall.
- **Dark squares:** use a light filament for them, not black: black blocks the LED light. Saturated colours distort the LED colours.
- **2x2 test board:** run the script with `-D HALF=31.5` and a short text, and place the part at x = -31.1 on the "Board 2x2" object.
- **Orientation:** the text reads correctly once the board is turned over; in the print orientation it appears upside down.

**Still to come** (waiting for real part dimensions):
- border cutouts for USB-C and the KCD11 switch
- LED windows
- flexure button for the charger module
- module holder with light guide
