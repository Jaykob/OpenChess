"""Generate the KiCad schematic of the OpenChess battery-build perfboard from ../perfboard/design.py.

    python3 hardware/kicad/gen_schematic.py [/path/to/KiCad/SharedSupport/symbols]

Writes, next to this script:
  openchess_perfboard.kicad_sch   the schematic (every part pin gets a short stub and a net label,
                                  power rails use power symbols)
  OpenChess.kicad_sym             project symbol library (copies of the KiCad library symbols used,
                                  plus the ESP32 DevKit and the IP5306 module)
  sym-lib-table, openchess_perfboard.kicad_pro

The perfboard parts and nets come from design.NETS, so schematic and perfboard layout cannot drift
apart: check_layout.py compares the netlist KiCad exports from this schematic with design.py.
The battery / charger / switch harness (off the perfboard) is added here for documentation.
"""
import copy
import math
import os
import sys
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "perfboard"))
from sexpr import Sym, parse, dump, find, first  # noqa: E402
import design  # noqa: E402

KICAD_SYMBOLS = sys.argv[1] if len(sys.argv) > 1 else "/Applications/KiCad/KiCad.app/Contents/SharedSupport/symbols"
PROJECT = "openchess_perfboard"
LIB = "OpenChess"
ROOT_UUID = str(uuid.uuid5(uuid.NAMESPACE_URL, "openchess-perfboard-root"))
G = 2.54


def uid(*parts):
    return str(uuid.uuid5(uuid.NAMESPACE_URL, "openchess/" + "/".join(map(str, parts))))


# ---------------------------------------------------------------------------
# Symbols
# ---------------------------------------------------------------------------
LIB_SOURCES = {
    "74xx": ["74AHCT125", "74HC595"],
    "Transistor_BJT": ["2N3906"],
    "Device": ["R", "C", "C_Polarized", "Battery_Cell"],
    "power": ["+5V", "+3V3", "GND", "PWR_FLAG"],
    "Connector": ["TestPoint"],
    "Connector_Generic": ["Conn_01x02", "Conn_01x03", "Conn_01x08"],
    "Switch": ["SW_SPST"],
}


def load_library_symbols():
    syms = {}
    for lib, names in LIB_SOURCES.items():
        tree = parse(open(os.path.join(KICAD_SYMBOLS, lib + ".kicad_sym"), encoding="utf-8").read())
        all_syms = {s[1]: s for s in find(tree, "symbol")}
        for n in names:
            syms[n] = flatten(all_syms[n], all_syms)
    return syms


def flatten(sym, all_syms):
    """Resolve (extends ...) so the symbol is self-contained, as KiCad does when it embeds one."""
    ext = first(sym, "extends")
    if not ext:
        return copy.deepcopy(sym)
    base = flatten(all_syms[ext[1]], all_syms)
    name = sym[1]
    out = [Sym("symbol"), name]
    props = find(sym, "property")
    for item in base[2:]:
        if isinstance(item, list) and item[0] == "property":
            continue
        if isinstance(item, list) and item[0] == "symbol":
            sub = copy.deepcopy(item)
            sub[1] = name + sub[1][len(base[1]):]
            out.append(sub)
            continue
        out.append(copy.deepcopy(item))
    # properties go before the unit sub-symbols
    idx = next(i for i, x in enumerate(out) if isinstance(x, list) and x[0] == "symbol")
    out[idx:idx] = copy.deepcopy(props)
    return out


def font(size=1.27, hide=False, justify=None, bold=False):
    f = [Sym("font"), [Sym("size"), size, size]]
    if bold:
        f.append([Sym("bold"), Sym("yes")])
    e = [Sym("effects"), f]
    if justify:
        e.append([Sym("justify")] + [Sym(j) for j in justify.split()])
    if hide:
        e.append([Sym("hide"), Sym("yes")])
    return e


def prop(name, value, x=0, y=0, hide=False, angle=0):
    return [Sym("property"), name, value, [Sym("at"), x, y, angle], font(hide=hide)]


def custom_symbol(name, ref, value, desc, left, right, half_w, pin_types):
    """Rectangle symbol; left/right are lists of pin names top to bottom (None = gap). Number = name."""
    n = max(len(left), len(right))
    top = (n - 1) * G / 2
    body = [Sym("symbol"), f"{name}_0_1",
            [Sym("rectangle"), [Sym("start"), -half_w, top + G], [Sym("end"), half_w, -top - G],
             [Sym("stroke"), [Sym("width"), 0.254], [Sym("type"), Sym("default")]],
             [Sym("fill"), [Sym("type"), Sym("background")]]]]
    pins = [Sym("symbol"), f"{name}_1_1"]
    for side, names in ((-1, left), (1, right)):
        for i, pn in enumerate(names):
            if pn is None:
                continue
            y = top - i * G
            pins.append([Sym("pin"), Sym(pin_types.get(pn, "bidirectional")), Sym("line"),
                         [Sym("at"), side * (half_w + G), y, 0 if side < 0 else 180], [Sym("length"), G],
                         [Sym("name"), pn, font()], [Sym("number"), pn, font()]])
    return [Sym("symbol"), name,
            [Sym("pin_numbers"), [Sym("hide"), Sym("yes")]],
            [Sym("pin_names"), [Sym("offset"), 1.016]],
            [Sym("exclude_from_sim"), Sym("no")], [Sym("in_bom"), Sym("yes")], [Sym("on_board"), Sym("yes")],
            prop("Reference", ref, 0, top + 2 * G), prop("Value", value, 0, -top - 2 * G),
            prop("Footprint", "", 0, 0, True), prop("Datasheet", "", 0, 0, True),
            prop("Description", desc, 0, 0, True),
            body, pins]


def esp32_symbol():
    left = design.esp_top[:]          # VIN ... EN
    right = design.esp_bottom[:]      # 3V3 ... D23
    left[left.index("GND")] = "GND2"
    right[right.index("GND")] = "GND1"
    types = {"VIN": "power_in", "GND1": "power_in", "GND2": "power_in", "3V3": "power_out", "EN": "input",
             "VP": "input", "VN": "input", "D34": "input", "D35": "input"}
    return custom_symbol("ESP32_DevKit_30", "ESP", "ESP32-WROOM-32 DevKit (30 pin)",
                         "ESP32 DevKit V1, 30 pin. GND1 and GND2 are connected on the DevKit.",
                         left, right, 12.7, types)


def ip5306_symbol():
    return custom_symbol("IP5306_Module", "U", "IP5306 module (upgrade version)",
                         "IP5306 charger + 5 V boost module, always-on output, on-board push button",
                         ["VIN", "BAT"], ["OUT", "GND"], 10.16,
                         {"VIN": "power_in", "BAT": "passive", "OUT": "power_out", "GND": "power_in"})


# ---------------------------------------------------------------------------
# Geometry helpers
# ---------------------------------------------------------------------------
def xform(x, y, rot, mirror):
    """Library point (y up) -> offset in schematic coordinates (y down)."""
    r = math.radians(rot)
    xr = x * math.cos(r) - y * math.sin(r)
    yr = x * math.sin(r) + y * math.cos(r)
    if mirror == "x":
        yr = -yr
    elif mirror == "y":
        xr = -xr
    return round(xr, 4), round(-yr, 4)


def xform_angle(a, rot, mirror):
    a = (a + rot) % 360
    if mirror == "x":
        a = (-a) % 360
    elif mirror == "y":
        a = (180 - a) % 360
    return a


def unit_pins(sym, unit):
    """Pins of one unit (body style 1), with unit 0 pins included."""
    res = []
    for sub in find(sym, "symbol"):
        _, u, style = sub[1].rsplit("_", 2)
        if int(u) in (0, unit) and int(style) in (0, 1):
            res += find(sub, "pin")
    return res


# ---------------------------------------------------------------------------
# Schematic building
# ---------------------------------------------------------------------------
class Sheet:
    def __init__(self, syms):
        self.syms = syms
        self.items = []
        self.used = set()
        self.pwr_n = 0
        self.flg_n = 0
        self.pin_nodes = {}   # "REF.PIN" -> schematic position (for wires)

    def place(self, lib_name, ref, value, x, y, rot=0, mirror=None, unit=1, nets=None, nc=(),
              stub=G, stubs=None, ref_at=None, val_at=None, hide_value=False, in_bom=True):
        """Place a symbol. nets: pin number -> net name. Each netted pin gets a stub plus a label/power symbol."""
        sym = self.syms[lib_name]
        self.used.add(lib_name)
        nets = nets or {}
        fields = {p[1]: p for p in find(sym, "property")}
        is_power = first(sym, "power") is not None

        def fpos(name, override):
            if override:
                return x + override[0], y + override[1]
            f = fields[name]
            dx, dy = xform(float(f[3][1]), float(f[3][2]), rot, mirror)
            return x + dx, y + dy

        e = [Sym("symbol"), [Sym("lib_id"), f"{LIB}:{lib_name}"], [Sym("at"), x, y, rot]]
        if mirror:
            e.append([Sym("mirror"), Sym(mirror)])
        e += [[Sym("unit"), unit], [Sym("body_style"), 1], [Sym("exclude_from_sim"), Sym("no")],
              [Sym("in_bom"), Sym("yes" if in_bom and not is_power else "no")],
              [Sym("on_board"), Sym("yes" if not is_power else "no")],
              [Sym("dnp"), Sym("no")], [Sym("uuid"), uid("sym", ref, unit)]]
        fa = 90 if rot in (90, 270) else 0   # KiCad adds the symbol rotation to field text
        rx, ry = fpos("Reference", ref_at)
        vx, vy = fpos("Value", val_at)
        e.append([Sym("property"), "Reference", ref, [Sym("at"), rx, ry, fa], font(hide=is_power)])
        e.append([Sym("property"), "Value", value, [Sym("at"), vx, vy, fa], font(hide=hide_value)])
        for fname in ("Footprint", "Datasheet", "Description"):
            val = fields[fname][2] if fname in fields else ""
            e.append([Sym("property"), fname, val, [Sym("at"), x, y, 0], font(hide=True)])
        pins = unit_pins(sym, unit)
        for p in pins:
            e.append([Sym("pin"), first(p, "number")[1], [Sym("uuid"), uid("pin", ref, unit, first(p, "number")[1])]])
        e.append([Sym("instances"), [Sym("project"), PROJECT,
                                     [Sym("path"), "/" + ROOT_UUID, [Sym("reference"), ref], [Sym("unit"), unit]]]])
        self.items.append(e)

        for p in pins:
            num = first(p, "number")[1]
            at = first(p, "at")
            px, py = xform(float(at[1]), float(at[2]), rot, mirror)
            px, py = round(x + px, 4), round(y + py, 4)
            self.pin_nodes[f"{ref}.{num}"] = (px, py)
            out = xform_angle(float(at[3]) + 180, rot, mirror)   # direction pointing away from the body
            if num in nc:
                self.items.append([Sym("no_connect"), [Sym("at"), px, py], [Sym("uuid"), uid("nc", ref, num)]])
            elif num in nets and nets[num]:
                dx, dy = round(math.cos(math.radians(out)), 4), -round(math.sin(math.radians(out)), 4)
                ln = (stubs or {}).get(num, stub)
                sx, sy = round(px + dx * ln, 4), round(py + dy * ln, 4)
                if ln:
                    self.wire((px, py), (sx, sy))
                self.attach(nets[num], sx, sy, out, f"{ref}.{num}")

    def wire(self, a, b):
        self.items.append([Sym("wire"), [Sym("pts"), [Sym("xy"), a[0], a[1]], [Sym("xy"), b[0], b[1]]],
                           [Sym("stroke"), [Sym("width"), 0], [Sym("type"), Sym("default")]],
                           [Sym("uuid"), uid("wire", a, b)]])

    def attach(self, net, x, y, out, key):
        if net in ("+5V", "+3V3", "GND"):
            base = 270 if net == "GND" else 90
            rot = (out - base) % 360
            self.pwr_n += 1
            va = None
            if int(out) % 180 == 0:      # horizontal: keep the text clear of the arrow head
                va = (6.35 if int(out) == 0 else -6.35, 0)
            self.place(net, f"#PWR{self.pwr_n:03d}", net, x, y, rot=rot, stub=0, val_at=va)
        elif net == "PWR_FLAG":
            pass
        else:
            just = {0: "left bottom", 90: "left bottom", 180: "right bottom", 270: "right bottom"}[int(out) % 360]
            self.items.append([Sym("label"), net, [Sym("at"), x, y, out],
                               font(justify=just), [Sym("uuid"), uid("label", key, net)]])

    def flag(self, net, x, y):
        """PWR_FLAG with a stub down to a power symbol / label."""
        self.flg_n += 1
        self.place("PWR_FLAG", f"#FLG{self.flg_n:02d}", "PWR_FLAG", x, y, nets={"1": net})

    def text(self, s, x, y, size=1.8, bold=False):
        self.items.append([Sym("text"), s, [Sym("exclude_from_sim"), Sym("no")], [Sym("at"), x, y, 0],
                           font(size, justify="left bottom", bold=bold), [Sym("uuid"), uid("text", s)]])

    def lib_symbols(self):
        out = [Sym("lib_symbols")]
        for n in sorted(self.used):
            s = copy.deepcopy(self.syms[n])
            s[1] = f"{LIB}:{n}"
            out.append(s)
        return out


def pin_nets():
    """design.NETS -> {ref: {pin: net}}, pads go to J4 (rows), J5 (columns) and TP1 (GND)."""
    res = {}
    for net, members in design.NETS.items():
        for m in members:
            ref, pin = m.split(".", 1)
            if ref == "PAD":
                if pin.startswith("ROW"):
                    ref, pin = "J4", pin[3:]
                elif pin.startswith("COL"):
                    ref, pin = "J5", pin[3:]
                else:
                    ref, pin = "TP1", "1"
            res.setdefault(ref, {})[pin] = net
    nc = {}
    for m in design.NO_CONNECT:
        ref, pin = m.split(".", 1)
        nc.setdefault(ref, set()).add(pin)
    return res, nc


def build():
    syms = load_library_symbols()
    syms["ESP32_DevKit_30"] = esp32_symbol()
    syms["IP5306_Module"] = ip5306_symbol()
    sh = Sheet(syms)
    N, NC = pin_nets()
    # pin naming differences between design.py and the KiCad symbols
    PIN_ALIAS = {"Q": {"E": "1", "B": "2", "C": "3"}, "C1": {"+": "1", "-": "2"}}

    def nets_of(ref):
        d = dict(N.get(ref, {}))
        alias = PIN_ALIAS.get(ref) or (PIN_ALIAS["Q"] if ref.startswith("Q") else {})
        return {alias.get(k, k): v for k, v in d.items()}

    # --- title notes
    sh.text("OpenChess plastic-PCB build with battery: perfboard schematic", 20.32, 17.78, 3, True)
    sh.text("Generated from hardware/perfboard/design.py by hardware/kicad/gen_schematic.py - do not edit by hand,"
            " change design.py and regenerate.", 20.32, 22.86, 1.5)

    # --- power path (off the perfboard)
    sh.text("Battery / power path (harness off the perfboard, JST-XH plugs)", 20.32, 33.02, 2, True)
    sh.place("Conn_01x02", "J6", "USB-C (charge only)", 30.48, 50.8, mirror="y",
             nets={"1": "USB_VBUS", "2": "GND"}, stubs={"1": 7.62}, val_at=(0, -5.08))
    sh.text("J6: 2-pin socket needs 5.1k CC pull-downs, otherwise use the 4-pin type plus resistors.",
            20.32, 86.36, 1.5)
    sh.text("SW1 switches only +5V. Charging works with SW1 off; the module LEDs show the charge level.",
            20.32, 90.17, 1.5)
    sh.flag("USB_VBUS", 86.36, 71.12)
    sh.place("IP5306_Module", "U3", "IP5306 module (upgrade version)", 88.9, 53.34,
             nets={"VIN": "USB_VBUS", "BAT": "VBAT", "OUT": "5V_MOD", "GND": "GND"})
    sh.place("Battery_Cell", "BT1", "LiPo 1S 5360105 (J1)", 50.8, 66.04,
             nets={"1": "VBAT", "2": "GND"}, ref_at=(5.08, -1.27), val_at=(5.08, 1.27))
    sh.place("SW_SPST", "SW1", "KCD11 rocker switch", 132.08, 50.8, nets={"1": "5V_MOD", "2": "+5V"})
    sh.flag("+5V", 152.4, 63.5)
    sh.flag("GND", 165.1, 63.5)
    sh.place("Conn_01x02", "J2", "XH 2p PWR (perfboard)", 187.96, 50.8, nets=nets_of("J2"),
             stubs={"2": 7.62}, val_at=(0, 6.35))

    # --- ESP32
    sh.text("ESP32 DevKit (5 V on VIN, 3.3 V for the row pull-ups)", 30.48, 104.14, 2, True)
    sh.place("ESP32_DevKit_30", "ESP1", "ESP32-WROOM-32 DevKit (30 pin)", 63.5, 137.16,
             nets=nets_of("ESP1"), nc=NC.get("ESP1", ()), stubs={"GND1": 7.62})

    # --- level shifter
    sh.text("Level shifter 3.3 V -> 5 V", 116.84, 83.82, 2, True)
    for u, y in zip((1, 2, 3, 4), (96.52, 116.84, 137.16, 157.48)):
        sh.place("74AHCT125", "U1", "74AHCT125", 129.54, y, unit=u, nets=nets_of("U1"), hide_value=u != 1,
                 val_at=(10.16, -5.08))
    sh.place("74AHCT125", "U1", "74AHCT125", 157.48, 172.72, unit=5, nets=nets_of("U1"), hide_value=True)
    sh.place("C", "C2", "100n", 170.18, 172.72, nets=nets_of("C2"))

    # --- shift register
    sh.text("Column select: 74HC595, output LOW = column ON", 190.5, 83.82, 2, True)
    sh.place("74HC595", "U2", "74HC595", 218.44, 119.38, nets=nets_of("U2"), nc=NC.get("U2", ()))
    sh.place("C", "C3", "100n", 246.38, 144.78, nets=nets_of("C3"))
    sh.place("C_Polarized", "C1", "1000u", 261.62, 144.78, nets=nets_of("C1"))
    sh.text("C1: 470-1000u, >= 6.3 V, bridges the short output dropout", 238.76, 165.1, 1.5)
    sh.text("when a charger is plugged in or pulled.", 238.76, 168.91, 1.5)

    # --- PNP column drivers
    sh.text("PNP column drivers (8x): 1k base resistor, emitter on +5V, collector feeds the 8 A3144 of"
            " one column", 101.6, 200.66, 2, True)
    for k in range(8):
        qx, qy = 119.38 + k * 30.48, 220.98
        rx = qx - 11.43
        qn = {p: n for p, n in nets_of(f"Q{k+1}").items() if p != "2"}   # base: wired to R below
        sh.place("2N3906", f"Q{k+1}", "2N3906", qx, qy, mirror="x", nets=qn,
                 ref_at=(7.62, -1.27), val_at=(8.89, 1.27))
        rn = nets_of(f"R{k+1}")
        sh.place("R", f"R{k+1}", "1k", rx, qy, rot=90, nets={"1": rn["1"]}, ref_at=(0, -2.54), val_at=(0, 2.54))
        sh.wire(sh.pin_nodes[f"R{k+1}.2"], sh.pin_nodes[f"Q{k+1}.2"])

    # --- row pull-ups
    sh.text("Row pull-ups to 3.3 V (A3144 outputs are open collector)", 289.56, 33.02, 2, True)
    for i in range(8):
        sh.place("R", f"R{9+i}", "10k", 294.64 + i * 12.7, 50.8, rot=180, nets=nets_of(f"R{9+i}"),
                 ref_at=(2.54, -1.27), val_at=(2.54, 1.27))

    # --- connectors to the plastic PCB and LED strip
    sh.text("To the plastic PCB (sensor matrix) and the LED strip", 289.56, 83.82, 2, True)
    sh.place("Conn_01x08", "J4", "rows: wires to the plastic PCB", 391.16, 106.68, nets=nets_of("J4"))
    sh.place("Conn_01x08", "J5", "columns: wires to the plastic PCB", 391.16, 139.7, nets=nets_of("J5"))
    sh.place("TestPoint", "TP1", "GND pad for the plastic PCB", 345.44, 116.84, nets=nets_of("TP1"))
    sh.place("R", "R17", "330", 345.44, 162.56, rot=90, nets=nets_of("R17"), ref_at=(0, -2.54), val_at=(0, 2.54))
    sh.place("Conn_01x03", "J3", "XH 3p LED strip (64x WS2812B)", 391.16, 165.1, nets=nets_of("J3"),
             stubs={"3": 15.24})
    sh.text("Firmware: SR_INVERT_OUTPUTS = 1 (PNP default), rows = INPUT with these external pull-ups.",
            289.56, 185.42, 1.5)
    sh.text("SPICE check of the column driver and row read path: hardware/sim/matrix_sim.py", 289.56, 190.5, 1.5)
    return sh


def write_all(sh):
    sch = [Sym("kicad_sch"), [Sym("version"), 20260306], [Sym("generator"), "eeschema"],
           [Sym("generator_version"), "10.0"], [Sym("uuid"), ROOT_UUID], [Sym("paper"), "A3"],
           [Sym("title_block"), [Sym("title"), "OpenChess perfboard (plastic-PCB build with battery)"],
            [Sym("rev"), "1"], [Sym("company"), "github.com/Jaykob/OpenChess"],
            [Sym("comment"), 1, "Generated from hardware/perfboard/design.py"]],
           sh.lib_symbols()] + sh.items + [
           [Sym("sheet_instances"), [Sym("path"), "/", [Sym("page"), "1"]]],
           [Sym("embedded_fonts"), Sym("no")]]
    with open(os.path.join(HERE, PROJECT + ".kicad_sch"), "w", encoding="utf-8") as f:
        f.write(dump(sch) + "\n")
    lib = [Sym("kicad_symbol_lib"), [Sym("version"), 20251024], [Sym("generator"), "openchess_gen"],
           [Sym("generator_version"), "1.0"]] + [copy.deepcopy(sh.syms[n]) for n in sorted(sh.used)]
    with open(os.path.join(HERE, LIB + ".kicad_sym"), "w", encoding="utf-8") as f:
        f.write(dump(lib) + "\n")
    with open(os.path.join(HERE, "sym-lib-table"), "w") as f:
        f.write('(sym_lib_table\n\t(version 7)\n\t(lib (name "OpenChess")(type "KiCad")'
                '(uri "${KIPRJMOD}/OpenChess.kicad_sym")(options "")(descr "OpenChess perfboard symbols"))\n)\n')
    pro = os.path.join(HERE, PROJECT + ".kicad_pro")
    if not os.path.exists(pro):
        with open(pro, "w") as f:
            f.write('{\n  "meta": {\n    "filename": "%s.kicad_pro",\n    "version": 3\n  }\n}\n' % PROJECT)


if __name__ == "__main__":
    sheet = build()
    write_all(sheet)
    print(f"wrote {PROJECT}.kicad_sch with {sum(1 for i in sheet.items if i[0] == 'symbol')} symbols")
