"""Single source of truth for the OpenChess battery-build perfboard.

- NETS: the intended circuit (part pin -> net), used for the KiCad schematic and as the reference.
- LAYOUT: where every part pin sits on a 24 x 30 hole perfboard (7 x 9 cm or cut from 6.5 x 14 cm), plus solder bridges,
  bare bus wires and insulated (enamelled) wires.

Coordinates: (x, y) hole index, x = 0..23 left to right (board letters A..X), y = 0..29 top to bottom
(board rows 1..30),
seen from the COMPONENT side.
"""

COLS, ROWS = 24, 30

# ---------------------------------------------------------------------------
# Parts and their pins on the board (component side view)
# ---------------------------------------------------------------------------
PARTS = {}

def part(ref, value, pins, kind):
    PARTS[ref] = {"value": value, "pins": pins, "kind": kind}

# ESP32 DevKit 30 pin, lying horizontally, USB to the LEFT board edge.
# Bottom pin row (y=11): 3V3 ... D23, top pin row (y=1): VIN ... EN
esp_bottom = ["3V3", "GND", "D15", "D2", "D4", "D16", "D17", "D5", "D18", "D19", "D21", "RX0", "TX0", "D22", "D23"]
esp_top    = ["VIN", "GND", "D13", "D12", "D14", "D27", "D26", "D25", "D33", "D32", "D35", "D34", "VN", "VP", "EN"]
esp_pins = {}
for i, n in enumerate(esp_bottom):
    esp_pins[n if n != "GND" else "GND1"] = (4 + i, 11)
for i, n in enumerate(esp_top):
    esp_pins[n if n != "GND" else "GND2"] = (4 + i, 1)
part("ESP1", "ESP32-WROOM-32 DevKit (30 pin)", esp_pins, "esp32")

def dip(x0, y_top, n):
    """DIP, notch left, pin 1 bottom-left, counter-clockwise."""
    half = n // 2
    pins = {}
    for i in range(half):
        pins[str(i + 1)] = (x0 + i, y_top + 3)          # bottom row, left -> right
        pins[str(n - i)] = (x0 + i, y_top)              # top row, left -> right = n .. half+1
    return pins

part("U1", "74AHCT125", dip(0, 20, 14), "dip")
part("U2", "74HC595", dip(8, 20, 16), "dip")

# PNP column drivers: legs E-B-C left to right at y=25, flat side towards the bottom edge
for k in range(8):
    part(f"Q{k+1}", "2N3906", {"E": (3*k, 25), "B": (3*k + 1, 25), "C": (3*k + 2, 25)}, "to92")
    # base resistor, vertical, top end bridged to the base
    part(f"R{k+1}", "1k", {"1": (3*k + 1, 29), "2": (3*k + 1, 26)}, "res_v")

# row pull-ups, vertical below the row pins
ROW_X = {"ROW1": 8, "ROW2": 9, "ROW3": 10, "ROW4": 12, "ROW5": 13, "ROW6": 14, "ROW7": 17, "ROW8": 18}
ROW_GPIO = {"ROW1": "D4", "ROW2": "D16", "ROW3": "D17", "ROW4": "D18", "ROW5": "D19", "ROW6": "D21", "ROW7": "D22", "ROW8": "D23"}
for i, (row, x) in enumerate(ROW_X.items()):
    part(f"R{9+i}", "10k", {"1": (x, 13), "2": (x, 16)}, "res_v")

part("R17", "330", {"1": (20, 13), "2": (20, 16)}, "res_v")
part("C1", "1000u", {"+": (16, 20), "-": (16, 21)}, "cap_el")
part("C2", "100n", {"1": (0, 19), "2": (1, 19)}, "cap")
part("C3", "100n", {"1": (9, 19), "2": (11, 19)}, "cap")
part("J2", "XH 2p PWR", {"1": (23, 17), "2": (23, 18)}, "xh")          # 1 = GND, 2 = +5V
part("J3", "XH 3p LED", {"1": (23, 20), "2": (23, 21), "3": (23, 22)}, "xh")  # +5V, GND, DIN

# wire pads for the plastic PCB matrix
PADS = {}
for row, x in ROW_X.items():
    PADS[row] = (x, 12)
for k in range(8):
    PADS[f"COL{k+1}"] = (3*k + 2, 26)
PADS["GND_MATRIX"] = (22, 23)   # on the J3 GND path, clear of the transistor bodies

# ---------------------------------------------------------------------------
# Intended circuit
# ---------------------------------------------------------------------------
NETS = {
    "+5V":  ["ESP1.VIN", "U1.14", "U2.16", "U2.10", "C1.+", "C2.1", "C3.1", "J2.2", "J3.1"] + [f"Q{k}.E" for k in range(1, 9)],
    "GND":  ["ESP1.GND1", "U1.1", "U1.4", "U1.7", "U1.10", "U1.13", "U2.8", "U2.13",
             "C1.-", "C2.2", "C3.2", "J2.1", "J3.2", "PAD.GND_MATRIX"],
    "+3V3": ["ESP1.3V3"] + [f"R{9+i}.2" for i in range(8)],
    "LED_3V3":   ["ESP1.D32", "U1.2"],
    "SER_3V3":   ["ESP1.D33", "U1.5"],
    "SRCLK_3V3": ["ESP1.D14", "U1.9"],
    "RCLK_3V3":  ["ESP1.D26", "U1.12"],
    "LED_5V":    ["U1.3", "R17.1"],
    "LED_DIN":   ["R17.2", "J3.3"],
    "SER":       ["U1.6", "U2.14"],
    "SRCLK":     ["U1.8", "U2.11"],
    "RCLK":      ["U1.11", "U2.12"],
}
QOUT = {"QA": "15", "QB": "1", "QC": "2", "QD": "3", "QE": "4", "QF": "5", "QG": "6", "QH": "7"}
for k, (q, pin) in enumerate(QOUT.items()):
    NETS[q] = [f"U2.{pin}", f"R{k+1}.1"]
    NETS[f"BASE{k+1}"] = [f"R{k+1}.2", f"Q{k+1}.B"]
    NETS[f"COL{k+1}"] = [f"Q{k+1}.C", f"PAD.COL{k+1}"]
for i, row in enumerate(ROW_X):
    NETS[row] = [f"ESP1.{ROW_GPIO[row]}", f"R{9+i}.1", f"PAD.{row}"]
# unused pins; ESP1.GND2 is tied to GND1 on the DevKit itself
NO_CONNECT = ["U2.9", "ESP1.GND2"] + [f"ESP1.{n}" for n in
              ["D15", "D2", "D5", "RX0", "TX0", "D13", "D12", "D27", "D25", "D35", "D34", "VN", "VP", "EN"]]

# ---------------------------------------------------------------------------
# Layout wiring (solder side)
# ---------------------------------------------------------------------------
def chain(*pts):
    return [(pts[i], pts[i + 1]) for i in range(len(pts) - 1)]

def line(x0, y0, x1, y1):
    pts = []
    if x0 == x1:
        s = 1 if y1 >= y0 else -1
        pts = [(x0, y) for y in range(y0, y1 + s, s)]
    else:
        s = 1 if x1 >= x0 else -1
        pts = [(x, y0) for x in range(x0, x1 + s, s)]
    return chain(*pts)

# bridges: solder bridges between adjacent holes (or short bare wire)
BRIDGES = []
# bare buses: (name, list of holes it is soldered to, drawn as a straight bare wire)
BUSES = []
# insulated wires: (net label, [points]) enamelled wire, soldered only at the two ends
WIRES = []

# --- rows: pin -> pad -> pull-up
for row, x in ROW_X.items():
    BRIDGES += chain((x, 11), (x, 12), (x, 13))
# --- 3V3: pin (4,11) down to the bus, bus along y=16
BRIDGES += line(4, 11, 4, 16)
BUSES.append(("+3V3", [(4, 16)] + [(x, 16) for x in ROW_X.values()]))
# --- +5V bus along y=18
BUSES.append(("+5V", [(0, 18), (4, 18), (8, 18), (14, 18), (16, 18), (23, 18)]))
BRIDGES += chain((0, 18), (0, 19), (0, 20))            # C2.1, U1.14
BRIDGES += chain((8, 18), (8, 19), (8, 20))            # U2.16
BRIDGES += [((8, 19), (9, 19))]                        # C3.1
BRIDGES += chain((14, 18), (14, 19), (14, 20))         # U2.10 /SRCLR
BRIDGES += chain((16, 18), (16, 19), (16, 20))         # C1.+
BRIDGES += chain((23, 18), (23, 19), (23, 20))         # J2 +5V -> J3 +5V (LED current path)
# --- GND bus along y=24
BUSES.append(("GND", [(0, 24), (3, 24), (5, 24), (6, 24), (15, 24), (16, 24), (21, 24), (22, 24)]))
BRIDGES += [((0, 23), (0, 24)), ((3, 23), (3, 24)), ((6, 23), (6, 24)), ((15, 23), (15, 24))]
BRIDGES += chain((16, 21), (16, 22), (16, 23), (16, 24))   # C1.-
BRIDGES += [((1, 19), (1, 20))]                            # C2.2 -> U1.13 (GND)
BRIDGES += [((11, 19), (11, 20))]                          # C3.2 -> U2.13 /OE (GND)
# under U1: pins 13 and 10 to pin 7
BRIDGES += [((1, 20), (1, 21)), ((4, 20), (4, 21))] + line(1, 21, 6, 21) + chain((6, 21), (6, 22), (6, 23))
# under U2: /OE (pin 13) to GND pin 8
BRIDGES += [((11, 20), (11, 21))] + line(11, 21, 15, 21) + chain((15, 21), (15, 22), (15, 23))
# J3 GND to the bus
BRIDGES += [((23, 21), (22, 21))] + chain((22, 21), (22, 22), (22, 23), (22, 24))
# --- PNP bank
for k in range(8):
    e, b, c = 3*k, 3*k + 1, 3*k + 2
    BRIDGES += chain((e, 25), (e, 26), (e, 27))        # emitter to the 5V rail
    BRIDGES += [((b, 25), (b, 26))]                    # base resistor top -> base
    BRIDGES += [((c, 25), (c, 26))]                    # collector -> column pad
BUSES.append(("+5V", [(3*k, 27) for k in range(8)]))

# --- insulated wires
WIRES += [
    ("LED_3V3",   [(13, 1), (1, 23)]),
    ("SER_3V3",   [(12, 1), (4, 23)]),
    ("SRCLK_3V3", [(8, 1), (5, 20)]),
    ("RCLK_3V3",  [(10, 1), (2, 20)]),
    ("LED_5V",    [(2, 23), (20, 13)]),
    ("LED_DIN",   [(20, 16), (23, 22)]),
    ("SER",       [(5, 23), (10, 20)]),
    ("SRCLK",     [(6, 20), (13, 20)]),
    ("RCLK",      [(3, 20), (12, 20)]),
    ("+5V",       [(4, 1), (4, 18)]),          # ESP32 VIN
    ("GND",       [(5, 11), (5, 24)]),         # ESP32 GND
    ("GND",       [(23, 17), (21, 24)]),       # J2 GND
    ("+5V",       [(21, 27), (23, 19)]),       # PNP emitter rail
]
for k, q in enumerate(QOUT):
    WIRES.append((q, [PARTS["U2"]["pins"][QOUT[q]], (3*k + 1, 29)]))
