# KiCad schematic

`openchess_perfboard.kicad_sch` is **generated** from [`../perfboard/design.py`](../perfboard/design.py), the single
source of truth for the perfboard. Do not edit it by hand: change `design.py` and regenerate, so the schematic and the
perfboard drawings cannot drift apart.

The schematic also shows the battery harness off the perfboard: USB-C socket, IP5306 module, LiPo, switch.
That part is documentation only and is not checked against the layout.

## Regenerate and check

KiCad 10 is needed (it provides `kicad-cli` and the symbol libraries).

```sh
KICAD=/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli      # macOS path
python3 hardware/kicad/gen_schematic.py                            # writes the schematic + project library
$KICAD sch erc --severity-all hardware/kicad/openchess_perfboard.kicad_sch
$KICAD sch export netlist --format kicadxml -o /tmp/net.xml hardware/kicad/openchess_perfboard.kicad_sch
python3 hardware/perfboard/check_layout.py /tmp/net.xml            # must end with "LAYOUT OK"
$KICAD sch export pdf -o hardware/kicad/openchess_perfboard.pdf hardware/kicad/openchess_perfboard.kicad_sch
```

## Files

| File | |
|---|---|
| `openchess_perfboard.kicad_sch` / `.kicad_pro` | the project. Open the `.kicad_pro` in KiCad |
| `openchess_perfboard.pdf` | printable schematic |
| `OpenChess.kicad_sym`, `sym-lib-table` | project symbol library: copies of the KiCad library symbols used, plus the ESP32 DevKit and the IP5306 module |
| `gen_schematic.py`, `sexpr.py` | the generator |

Pin numbering notes: the 2N3906 symbol numbers its pins 1 = E, 2 = B, 3 = C (TO-92 E-B-C). The ESP32 DevKit symbol
uses the silkscreen names (VIN, D4, ...) as pin numbers.
