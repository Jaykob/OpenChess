# Wiring plan: plastic-PCB build with battery

Based on [joojoooo's build guide](https://joojoooo.github.io/OpenChess) (Plastic PCB, MakerWorld 1953392).
This file covers two things:
- the **perfboard**: ESP32, level shifter, shift register, PNP column drivers
- the **battery extension**: LiPo, IP5306 charger/boost module, power switch, USB-C charging port

The matrix on the plastic PCB (sensors, LED strip) is built exactly as in the original guide.

## 1. Parts

| Ref | Part | Qty |
|---|---|---|
| ESP32 | ESP32-WROOM-32 DevKit, 30 pin | 1 |
| U1 | 74AHCT125N (level shifter 3.3 V → 5 V), DIP-14 | 1 |
| U2 | 74HC595N (shift register), DIP-16 | 1 |
| Q1–Q8 | 2N3906 PNP, TO-92 | 8 |
| R1–R8 | 1 kΩ (PNP base resistor) | 8 |
| R9–R16 | 10 kΩ (row pull-ups to 3.3 V) | 8 |
| R17 | 330 Ω (in series with LED data) | 1 |
| C1 | 470–1000 µF, ≥ 6.3 V electrolytic (mount lying flat) | 1 |
| C2, C3 | 100 nF ceramic (one right at U1, one right at U2) | 2 |
| PWR | IP5306 charger/boost module, "upgrade version" (25 × 16 mm, side push button on board, 4 LEDs along one short edge) | 1 |
| SW | KCD11 rocker switch, 10 × 15 mm | 1 |
| USB | USB-C panel socket, 2-pin (needs 5.1 kΩ on CC!) | 1 |
| BAT | LiPo 5360105, 1S, with protection circuit | 1 |
| | **dot** perfboard (one pad per hole, not stripboard) with at least 24 × 30 holes, e.g. 7 × 9 cm, JST-XH connectors (2- and 3-pin), 22 AWG silicone wire, 0.45 mm enamelled wire | |

> **2N3906 pinout:** flat side facing you, legs down: **E – B – C** (left to right).
> Careful: the BC557 is the other way round (C – B – E).

## 2. Power path (battery extension)

```mermaid
flowchart LR
  USB["USB-C socket<br/>(charging only)"] -- "VBUS / GND · 22 AWG" --> CD42
  BAT["LiPo 5360105<br/>3.7 V"] <-- "J1 · XH 2-pin · 22 AWG" --> CD42["MH-CD42<br/>IP5306"]
  CD42 -- "OUT +5 V" --> SW["KCD11<br/>switch"]
  SW -- "+5 V · J2 · XH 2-pin" --> PCB["Perfboard<br/>5V rail + C1"]
  CD42 -- "GND (direct)" --> PCB
  PCB -- "J3 · XH 3-pin<br/>5 V / GND / DIN" --> LED["LED strip<br/>64× WS2812B"]
  PCB --> ESP["ESP32 VIN"]
```

- **The battery never feeds anything directly.** The IP5306 boosts the 3.0–4.2 V of the cell to 5 V. Everything behind the switch runs on 5 V:
  - **LED strip:** fed straight from the 5V rail. The ESP32 only sends the data signal.
  - **ESP32:** gets 5 V on VIN. Its own regulator makes 3.3 V.
- **Switch:** it sits only in the +5 V line between the CD42 output and the perfboard. GND runs straight through.
- **Switch off:** the board is off. Charging still works: the IP5306 turns its output on while a charger is plugged in, but the switch keeps the board disconnected.
- **Switch on while charging:** the board runs from the charger and the battery charges.
- **USB-C socket:** charging only. Firmware updates come via OTA. With the bottom cover off, the ESP32's own USB port works too.
- **Push button:** the upgrade-version module has its own side-actuated push button (also brought out as a KEY pad). It is pressed from outside through a flexure in the case wall.

### MH-CD42 (IP5306) behaviour

Sources:
- [IP5306 datasheet V1.10](https://done.land/assets/files/ip5306_datasheet.pdf) (Injoinic)
- [done.land: MH-CD42](https://done.land/components/power/powersupplies/battery/chargers/charge-discharge/ip5306/mh-cd42)

| Situation | What happens |
|---|---|
| Battery connected | **Upgrade version: the 5 V output is always on**, regardless of load (seller: "Always-On 5V"). The standard version instead turns off below 45 mA after 32 s and turns on again when a load is connected. |
| Switch off | The board is disconnected, but the module's boost converter keeps running with no load. Its idle current still has to be measured (see bring-up). |
| Charger plugged in | Charges at up to 2 A. The output is **always on** (passed through from the charger). |
| Charger plugged in or pulled | **The output may drop out briefly**, so the ESP32 may reboot. Use a large C1 (1000 µF). After a reboot, a running game resumes automatically if the pieces are still in place. |
| Battery < about 2.8–2.9 V | Over-discharge protection cuts off. |
| Button short press (30 ms–2 s) | Output and charge LEDs on. |
| Button long press (> 2 s) | Output and LEDs off. A double press toggles the flashlight LED (datasheet); on some clones it turns the output off instead. |
| Load > about 4 A | Emergency shutdown. |

**LED display (4 LEDs)**
- **Charging:** the LED for the current level blinks at 1.5 Hz, the ones below are lit.
- **Full:** all 4 lit steadily.
- **On battery:** 1–4 LEDs show the charge level in 25 % steps. Below 3 %, LED 1 blinks.
- **Timeout:** on battery the LEDs go dark after a while. A short button press shows the level again.

Pads on the upgrade version (seller diagram, check the silkscreen): **VCC (5 V out), GND, BAT, GND, GND, Vin**.

The push button is useful for two things:
- showing the charge level without a charger
- turning the boost converter off (long press) before storing the board for a long time, if the idle current turns out to be noticeable

## 3. Perfboard connections

**Drawings and checks** (all generated from one source, [`perfboard/design.py`](perfboard/design.py)):

| What | File |
|---|---|
| Schematic (KiCad 10, incl. the battery harness) | [`kicad/openchess_perfboard.pdf`](kicad/openchess_perfboard.pdf), project in [`kicad/`](kicad/) |
| Perfboard, component side | [`perfboard/perfboard_component_side.svg`](perfboard/perfboard_component_side.svg) |
| Perfboard, solder side (mirrored, as you hold it while soldering) | [`perfboard/perfboard_solder_side.svg`](perfboard/perfboard_solder_side.svg) |
| Layout check (connectivity, shorts, KiCad netlist comparison) | [`perfboard/check_layout.py`](perfboard/check_layout.py) |
| SPICE simulation of column driver and row read path | [`sim/`](sim/README.md) |

The KiCad ERC passes with 0 violations, and the netlist exported from the schematic is identical to the perfboard layout.

There are three supply rails:
- **5V** (from J2)
- **GND**
- **3V3** (from the ESP32's 3V3 pin, only for the pull-ups)

**ESP32**

| ESP32 pin | Connection |
|---|---|
| VIN | 5V rail |
| GND (both) | GND rail |
| 3V3 | 3V3 rail → R9–R16 |
| GPIO 32 | U1 pin 2 (1A) → LED data |
| GPIO 33 | U1 pin 5 (2A) → SER |
| GPIO 14 | U1 pin 9 (3A) → SRCLK |
| GPIO 26 | U1 pin 12 (4A) → RCLK |
| GPIO 4, 16, 17, 18, 19, 21, 22, 23 | one matrix **row** each, plus 10 kΩ each to 3V3 |

On the 30-pin DevKit the GPIOs are conveniently split, but check the labels on your board anyway:
- All row GPIOs are on **one** side (3V3, GND, D4…D23).
- All four level-shifter signals are on the **other** side (VIN, GND, D14, D26, D33, D32).

**U1: 74AHCT125 (DIP-14)**

| Pin | Function | Connection |
|---|---|---|
| 1, 4, 10, 13 | /OE (all four buffers always enabled) | GND |
| 7 | GND | GND |
| 14 | VCC | 5V + C2 (100 nF to GND) |
| 2 → 3 | 1A → 1Y | GPIO 32 → **R17 330 Ω** → J3 DIN (LED) |
| 5 → 6 | 2A → 2Y | GPIO 33 → U2 pin 14 (SER) |
| 9 → 8 | 3A → 3Y | GPIO 14 → U2 pin 11 (SRCLK) |
| 12 → 11 | 4A → 4Y | GPIO 26 → U2 pin 12 (RCLK) |

**U2: 74HC595 (DIP-16)**

| Pin | Function | Connection |
|---|---|---|
| 16 | VCC | 5V + C3 (100 nF to GND) |
| 8 | GND | GND |
| 10 | /SRCLR | 5V |
| 13 | /OE | GND |
| 14 / 11 / 12 | SER / SRCLK / RCLK | from U1 (see above) |
| 9 | QH' | not connected |
| 15, 1, 2, 3, 4, 5, 6, 7 | QA … QH | each through **1 kΩ** (R1–R8) to the base of Q1–Q8 |

**Q1–Q8: 2N3906 (one transistor per column)**

| Terminal | Connection |
|---|---|
| Emitter | 5V rail |
| Base | 1 kΩ → output QA…QH of U2 |
| Collector | **column wire** (VCC of all 8 sensors in that column) |

> **Order doesn't matter:** the firmware's calibration works out which row is on which GPIO and which column is on which
> transistor. The same goes for the LED order. That's one less thing to get wrong while soldering.

The firmware in this fork drives PNP column transistors by default: the shift register outputs are inverted. The setting is
"Invert Shift Register outputs for PNP" under Hardware in the WebUI. Untick it only for a build without transistors.

**Sensor GND and LED GND** from the plastic PCB go to the GND rail, as in the original guide.

## 4. Connectors (JST-XH 2.54 mm)

| Connector | Pins | Where | Why |
|---|---|---|---|
| **J1 BAT** | 2 | between LiPo and CD42 | **unplug the battery before soldering.** The most important safety feature. |
| **J2 PWR** | 2 | switch → perfboard | the perfboard can be removed without desoldering |
| **J3 LED** | 3 | perfboard → LED strip (5V, GND, DIN) | same reason; XH is rated 3 A |
| Rows / columns | 16 | **solder directly** (recommended) | less height and 16 fewer failure points; the ESP32 updates via OTA, so the perfboard rarely comes out |

- **Check polarity with a multimeter before plugging in the first time.** Red and black are not always wired the same way on pre-crimped XH leads and on batteries.
- **Never crimp enamelled wire directly.** Strip and tin it, solder it to a short piece of stranded wire, and insulate with heat shrink.
- **If you do want plugs for rows and columns:** use right-angle (lying) headers. Straight XH headers with a plug in place are too tall (see section 5).
- **USB-C socket lead:** the socket comes with a **PH2.0 lead** (2 mm pitch, smaller than XH). The easiest way is to cut the plug off and solder the wires straight to VIN/GND on the CD42.

## 5. Space and height

- **Height:** there are **at most 12 mm** between the plastic PCB and the bottom cover, only 8 mm with the optional LED spacers. The perfboard, including all parts and the solder joints underneath, has to fit below that.
  - **ESP32:** solder it flat, without female headers. The plastic strip of the pin header acts as a spacer; cut the pins flush. That gives about 9–10 mm.
  - **DIP sockets:** they raise the ICs by about 3 mm. With sockets you end up at about 10–11 mm, which only fits **without** LED spacers.
  - **Transistors and C1:** seat the transistors low or bend them flat, and mount the C1 electrolytic lying down.
- **Layout** (24 × 30 holes, columns A–X and rows 1–30 as printed on the board; see the drawings in section 3):
  - ESP32 lying flat across rows 2–12, USB port towards the left edge, so it is reachable with the cover off.
  - Row pads in row 13, the pull-ups R9–R16 below them (rows 14–17).
  - U1 and U2 in rows 21–24, C1 lying flat next to U2.
  - Q1–Q8 in row 26 with the column pads in row 27 and the base resistors R1–R8 down to row 30.
  - J2 and J3 on the right edge (column X), close to the 5V/GND rails.
- **Board type:** a **dot** perfboard with one pad per hole. A stripboard (copper strips joining whole rows) does not work with this layout: it would short most nets.
- **Cutting a larger board** down to 24 × 30 holes:
  - Cut **through the next row of holes** after the last one you keep. The holes act like a perforation, and the pads of the last row stay intact.
  - **Use a cutter, not a jigsaw:**
    - Lay a steel ruler along the 31st row of holes and score firmly 5–10 times from each side.
    - Then snap the board over a table edge and file the edge smooth.
    - A jigsaw shakes the board, tears off pads and rarely cuts straight. If the board will not snap, use a fine hacksaw with the board clamped down.
  - If the edge shows glass fibre (FR4), do not breathe in the dust: score instead of sawing, or wet the board. Brown paper-based material (FR2) snaps easily.
  - Check that the result fits the 75 × 95 mm recess in the modified bottom cover (it should: about 65 × 78 mm).
- **Position in the case:**
  - **Perfboard:** in the centre, as in the original.
  - **CD42, switch and USB-C socket:** at the existing USB cutout in the border, together with the window for the charge LEDs.
  - **LiPo:** in a printed frame on the bottom cover, away from the centre (ESP32) and at least 7 mm from the edge (cover clips).
- **Protecting the LiPo:**
  - The back of the plastic PCB has **bare wires and sharp solder joints**. Cover the battery on top (Kapton plus a printed lid or foam) so nothing can press on it or pierce it.
  - Fix it with foam tape, **not** with superglue or hot glue directly on the cell.

**Wire gauges**

| Line | Material |
|---|---|
| USB-C → CD42, LiPo ↔ CD42, CD42 → switch → J2, J3 5V/GND to the strip | 22 AWG silicone wire |
| Rows, columns, LED data, matrix on the plastic PCB | 0.45 mm enamelled wire, or as in the original guide |

## 6. Bring-up (in this order)

1. **Perfboard without ICs, battery unplugged:** power it through the ESP32's USB port. Measure:
   - 5V rail ≈ 4.7–5 V
   - 3V3 rail ≈ 3.3 V
   - no short between the rails
2. **Charging test:** connect a USB-C charger with a C-to-C cable. The CD42 LEDs must show charging.
   - If it only charges with an A-to-C cable, the socket is missing the 5.1 kΩ resistors on CC.
   - Fix: use the 4-pin version and add 5.1 kΩ from CC1 and CC2 to GND.
3. **Power-on test:** battery on J1, switch on. The output must read about 5 V.
   - **Idle current:** switch off, multimeter (mA range) in the battery lead. A few hundred µA is fine. Several mA would empty the battery within a few weeks. In that case, long-press the button before storing the board, and recharge it every few months.
   - Check whether a long press turns the output off on this version, and a short press turns it back on.
   - Plug the charger in and out while the board is running. If the ESP32 reboots, increase C1 (e.g. 2 × 1000 µF).
4. **Insert the ICs**, with the notch the right way round.
5. **Flash the firmware** with the [Web Flasher](https://jaykob.github.io/OpenChess/flash.html) over the ESP32's USB port, with the **battery switch off**.
6. **Run the calibration** in the WebUI (it maps rows, columns and LEDs).
7. **Brightness:** 64 LEDs at full white draw over 3 A, but the CD42 delivers at most 2.4 A.
   - If the board reboots or flickers during full-board animations, lower the brightness in the WebUI to about 60–70 %.
