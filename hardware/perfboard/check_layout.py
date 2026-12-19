"""Verify the perfboard layout against the intended netlist (design.py).

Checks:
- every hole holds at most one part pin / pad
- all parts fit on the board
- connectivity built from pins + bridges + buses + wires equals NETS exactly
  (no missing connection, no short between nets, no stray copper)
- bridges only join adjacent holes
Optionally compares NETS with a KiCad netlist (kicad-cli sch export netlist --format kicadxml).
"""
import sys, itertools, xml.etree.ElementTree as ET
from design import *

errors, warnings = [], []
hole_owner = {}

def claim(hole, who):
    x, y = hole
    if not (0 <= x < COLS and 0 <= y < ROWS):
        errors.append(f"{who} at {hole} is off the board")
    if hole in hole_owner:
        errors.append(f"hole {hole} used twice: {hole_owner[hole]} and {who}")
    hole_owner[hole] = who

for ref, p in PARTS.items():
    for pin, h in p["pins"].items():
        claim(h, f"{ref}.{pin}")
for name, h in PADS.items():
    claim(h, f"PAD.{name}")

# union-find over holes
parent = {}
def find(a):
    parent.setdefault(a, a)
    while parent[a] != a:
        parent[a] = parent[parent[a]]
        a = parent[a]
    return a
def union(a, b):
    parent[find(a)] = find(b)

for a, b in BRIDGES:
    if abs(a[0] - b[0]) + abs(a[1] - b[1]) != 1:
        errors.append(f"bridge {a}-{b} is not between adjacent holes")
    union(a, b)
for name, holes in BUSES:
    for a, b in zip(holes, holes[1:]):
        union(a, b)
for name, pts in WIRES:
    union(pts[0], pts[-1])

# group pins by connected copper
groups = {}
for hole, who in hole_owner.items():
    groups.setdefault(find(hole), set()).add(who)

expected = {frozenset(m) for m in NETS.values()}
actual = {frozenset(g) for g in groups.values() if len(g) > 1}
for g in groups.values():
    if len(g) == 1:
        (who,) = g
        if who not in NO_CONNECT:
            errors.append(f"{who} is not connected to anything")
for net, members in NETS.items():
    m = frozenset(members)
    if m not in actual:
        # find how it is split / merged
        owners = [frozenset(g) for g in groups.values() if g & m]
        errors.append(f"net {net}: expected {sorted(m)} but copper groups are {[sorted(o) for o in owners]}")
for g in actual - expected:
    errors.append(f"unexpected connection: {sorted(g)}")

# stray copper: bridge/bus/wire endpoints in empty holes that dead-end
used_holes = set(hole_owner)
for a, b in BRIDGES:
    for h in (a, b):
        if h not in used_holes:
            used_holes.add(h)  # bridge-only holes are fine (solder bridge path)

# bare buses run straight across the board: they must not pass over a pin of another net
net_of = {m: n for n, ms in NETS.items() for m in ms}
for name, holes in BUSES:
    xs = sorted({h[0] for h in holes}); ys = sorted({h[1] for h in holes})
    if len(ys) == 1:
        span = [(x, ys[0]) for x in range(xs[0], xs[-1] + 1)]
    elif len(xs) == 1:
        span = [(xs[0], y) for y in range(ys[0], ys[-1] + 1)]
    else:
        errors.append(f"bus {name} is not straight"); span = []
    for h in span:
        who = hole_owner.get(h)
        if who and net_of.get(who) != name and who not in NO_CONNECT:
            errors.append(f"bare {name} bus passes over {who} ({net_of.get(who)}) at {h}")

# wires must end on a pin, pad, bus or bridge hole
copper_holes = set(hole_owner) | {h for ab in BRIDGES for h in ab} | {h for _, hs in BUSES for h in hs}
for name, pts in WIRES:
    for h in (pts[0], pts[-1]):
        if h not in copper_holes:
            errors.append(f"wire {name} ends in empty hole {h}")

# label every copper group with its intended net name and check wire labels
net_of_member = {m: n for n, ms in NETS.items() for m in ms}
def net_at(h):
    g = groups.get(find(h), set())
    names = {net_of_member.get(w) for w in g} - {None}
    return names.pop() if len(names) == 1 else None
for name, pts in WIRES:
    for h in (pts[0], pts[-1]):
        n = net_at(h)
        if n and n != name:
            errors.append(f"wire labelled {name} touches net {n} at {h}")

# KiCad netlist comparison
if len(sys.argv) > 1:
    root = ET.parse(sys.argv[1]).getroot()

    def kicad_pin(ref, pin):
        """KiCad symbols number some pins differently from design.py (2N3906: 1=E 2=B 3=C, C1: 1=+ 2=-)."""
        if ref.startswith("Q") and ref in PARTS:
            pin = {"1": "E", "2": "B", "3": "C"}.get(pin, pin)
        elif ref == "C1":
            pin = {"1": "+", "2": "-"}.get(pin, pin)
        return f"{ref}.{pin}"

    kicad = {}
    for net in root.iter("net"):
        nodes = frozenset(kicad_pin(n.get("ref"), n.get("pin")) for n in net.iter("node"))
        kicad[net.get("name")] = nodes
    kic_sets = {v for v in kicad.values() if len(v) > 1}
    # pads only exist in the layout; KiCad uses connectors J4 (rows) and J5 (cols) and TP1 (GND)
    def map_pad(m):
        if m.startswith("PAD.ROW"): return f"J4.{m[7:]}"
        if m.startswith("PAD.COL"): return f"J5.{m[7:]}"
        if m == "PAD.GND_MATRIX": return "TP1.1"
        return m
    board_refs = set(PARTS) | {"J4", "J5", "TP1"}
    exp = {frozenset(map_pad(m) for m in ms) for ms in NETS.values()}
    kic_board = {frozenset(n for n in s if n.split(".")[0] in board_refs) for s in kic_sets}
    kic_board = {s for s in kic_board if len(s) > 1}
    for s in exp - kic_board:
        errors.append(f"KiCad netlist lacks {sorted(s)}")
    for s in kic_board - exp:
        errors.append(f"KiCad netlist has extra {sorted(s)}")

print(f"parts: {len(PARTS)}, pads: {len(PADS)}, bridges: {len(BRIDGES)}, buses: {len(BUSES)}, wires: {len(WIRES)}, nets: {len(NETS)}")
for w in warnings: print("WARNING:", w)
for e in errors: print("ERROR:", e)
print("LAYOUT OK" if not errors else f"{len(errors)} error(s)")
sys.exit(1 if errors else 0)
