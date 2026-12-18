# 3D print modifications

These OpenSCAD files modify parts of the [OpenChess Plastic PCB model](https://makerworld.com/en/models/1953392-openchess-plastic-pcb)
for the battery build described in [../WIRING.md](../WIRING.md). The original meshes are not included: export them from
the MakerWorld 3MF in their original object coordinates and pass the path with `-D`.

| File | Part | Changes |
|---|---|---|
| `bottom_cover_mods.scad` | BottomCover | PCB recess enlarged to 75 × 95 mm (for a 7 × 9 cm perfboard), LiPo frame (5360105), engraved "USB" marker |

```sh
openscad -D 'cover="BottomCover.stl"' -o BottomCover_mod.stl bottom_cover_mods.scad
```

**Orientation**
- The engraved arrow on the inside of the cover points to the wall with the USB-C cutout.
- The battery then sits along the wall next to the charger-module corner.
- In Orca, use "Replace with STL" on the original BottomCover. It keeps the print orientation (plate on the bed, clips and frame pointing up).

**Still to come** (waiting for real part dimensions):
- border cutouts for USB-C and the KCD11 switch
- LED windows
- flexure button for the charger module
- module holder with light guide
