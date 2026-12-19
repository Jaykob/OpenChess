"""SPICE check of the sensor matrix: PNP column driver (74HC595 -> 1k -> 2N3906) and the row read path.

Runs on the ngspice shared library that ships with KiCad (no extra install):
    python3 hardware/sim/matrix_sim.py [path/to/libngspice.dylib]

What it checks
  1. DC, worst cases: is the PNP saturated, does every A3144 get >= 4.5 V (its minimum supply),
     how much base current does the 74HC595 have to deliver.
  2. Transient of the real scan step: the firmware latches the shift register (RCLK) so column k
     switches off and column k+1 switches on at the same instant, then waits 100 us before it
     reads the rows. We measure when the new column reaches 4.5 V, when the old one has collapsed
     and when the row line has settled to a valid ESP32 logic level.

Model assumptions (conservative where it matters)
  - A3144 supply current 4.4 mA typ, 9 mA max per sensor (Allegro datasheet), modelled as a resistor.
  - A3144 output: open collector, modelled as a switch that conducts when its supply is above 3.6 V
    and a magnet is present. Output leakage when off: 10 uA max per sensor (datasheet max at 24 V,
    real value at 3.3 V is far lower); all 8 sensors on a row leak at the same time in the worst case.
  - Column wire + 8 sensor pins: 150 pF. Row wire + 8 sensor outputs + ESP32 input: 150 pF.
  - 74HC595 output resistance 50 ohm typ, 110 ohm worst case (from VOH/VOL specs at 4.5 V).
  - ESP32 input thresholds: VIH = 0.75 * 3.3 V = 2.475 V, VIL = 0.25 * 3.3 V = 0.825 V.
  - The sensor's own internal power-on time is not part of the SPICE model; it is discussed in
    the README next to the results.
"""
import ctypes as C
import os
import sys

LIB = sys.argv[1] if len(sys.argv) > 1 else "/Applications/KiCad/KiCad.app/Contents/Frameworks/libngspice.0.dylib"
HERE = os.path.dirname(os.path.abspath(__file__))

Q2N3906 = (".model Q2N3906 PNP(Is=1.41f Xti=3 Eg=1.11 Vaf=18.7 Bf=180.7 Ne=1.5 Ise=0 Ikf=80m Xtb=1.5 "
           "Br=4.977 Nc=2 Isc=0 Ikr=0 Rc=2.5 Cjc=9.728p Mjc=.5776 Vjc=.75 Fc=.5 Cje=8.063p Mje=.3677 "
           "Vje=.75 Tr=33.42n Tf=179.3p Itf=.4 Vtf=4 Xtf=6 Rb=10)")

VIH, VIL, VCC_MIN = 0.75 * 3.3, 0.25 * 3.3, 4.5


class Spice:
    class VecInfo(C.Structure):
        _fields_ = [("vname", C.c_char_p), ("v_type", C.c_int), ("v_flags", C.c_short),
                    ("v_realdata", C.POINTER(C.c_double)), ("v_compdata", C.c_void_p), ("v_length", C.c_int)]

    def __init__(self, path):
        self.lib = C.CDLL(path)
        self.out = []
        SC = C.CFUNCTYPE(C.c_int, C.c_char_p, C.c_int, C.c_void_p)
        CE = C.CFUNCTYPE(C.c_int, C.c_int, C.c_bool, C.c_bool, C.c_int, C.c_void_p)
        self._sc = SC(lambda s, i, u: (self.out.append(s.decode(errors="replace")), 0)[1])
        self._ss = SC(lambda s, i, u: 0)
        self._ce = CE(lambda *a: 0)
        self.lib.ngSpice_Init(self._sc, self._ss, self._ce, None, None, None, None)
        self.lib.ngGet_Vec_Info.restype = C.POINTER(self.VecInfo)

    def run(self, netlist):
        lines = [l for l in netlist.strip().splitlines()]
        arr = (C.c_char_p * (len(lines) + 1))(*[l.encode() for l in lines], None)
        self.out.clear()
        if self.lib.ngSpice_Circ(arr) != 0 or self.lib.ngSpice_Command(b"run") != 0:
            raise RuntimeError("\n".join(self.out))
        errs = [l for l in self.out if "error" in l.lower()]
        if errs:
            raise RuntimeError("\n".join(errs))

    def vec(self, name):
        p = self.lib.ngGet_Vec_Info(name.encode())
        if not p:
            raise KeyError(name)
        v = p.contents
        return [v.v_realdata[i] for i in range(v.v_length)]


def column(k, drive, ro595, rsens, extra=""):
    """One column: 595 output (ideal source `drive` + output resistance) -> 1k -> PNP -> 8 sensors."""
    return f"""
R595_{k} d{k} q{k} {ro595}
RB{k} q{k} b{k} 1k
Q{k} c{k} b{k} vdd Q2N3906
RS{k} c{k} 0 {rsens / 8}
CC{k} c{k} 0 150p
{drive}{extra}"""


def dc_case(sp, vdd, isens, ro595, temp):
    rsens = 5.0 / isens
    net = f"""dc case
{Q2N3906}
.temp {temp}
VDD vdd 0 {vdd}
VD1 d1 0 0
{column(1, "", ro595, rsens)}
VD2 d2 0 {vdd}
{column(2, "", ro595, rsens)}
.op
.end"""
    sp.run(net)
    vc, vb, vq = sp.vec("c1")[0], sp.vec("b1")[0], sp.vec("q1")[0]
    ib = (vq - vb) / 1000.0
    ic = vc / (rsens / 8)
    return {"vdd": vdd, "isens_mA": isens * 1e3, "ro595": ro595, "temp": temp,
            "vcol": vc, "vce": vdd - vc, "ib_mA": -ib * 1e3, "ic_mA": ic * 1e3,
            "beta_forced": ic / -ib if ib else 0, "voff": sp.vec("c2")[0]}


def tran_case(sp, magnet_old, magnet_new, ileak, ro595=110, isens=9e-3, vdd=4.75):
    """Column 1 is active, at t=10us the latch switches to column 2. Row line has a sensor in both."""
    rsens = 5.0 / isens
    t0 = 10e-6
    drive1 = f"VD1 d1 0 PULSE(0 {vdd} {t0} 20n 20n 1 2)\n"     # inverted logic: low = column on
    drive2 = f"VD2 d2 0 PULSE({vdd} 0 {t0} 20n 20n 1 2)\n"
    sw = ""
    if magnet_old:
        sw += "S1 row 0 c1 0 HALL\n"
    if magnet_new:
        sw += "S2 row 0 c2 0 HALL\n"
    net = f"""tran case
{Q2N3906}
.model HALL SW(VT=3.6 VH=0.05 RON=60 ROFF=1G)
VDD vdd 0 {vdd}
V33 v33 0 3.3
{column(1, drive1, ro595, rsens)}
{column(2, drive2, ro595, rsens)}
RPU v33 row 10k
CROW row 0 150p
ILEAK row 0 {8 * ileak}
{sw}
.tran 5n 120u
.end"""
    sp.run(net)
    t = sp.vec("time")
    return t, sp.vec("c1"), sp.vec("c2"), sp.vec("row")


def cross(t, v, level, rising, after):
    for i in range(1, len(t)):
        if t[i] < after:
            continue
        if rising and v[i - 1] < level <= v[i] or (not rising) and v[i - 1] > level >= v[i]:
            f = (level - v[i - 1]) / (v[i] - v[i - 1])
            return t[i - 1] + f * (t[i] - t[i - 1])
    return None


def last_cross(t, v, level, after):
    """Time of the last crossing of `level` after `after` (settling time)."""
    res = None
    for i in range(1, len(t)):
        if t[i] >= after and (v[i - 1] - level) * (v[i] - level) < 0:
            res = t[i]
    return res


def value_at(t, v, at):
    for i in range(1, len(t)):
        if t[i] >= at:
            return v[i]
    return v[-1]


def svg_plot(path, t, series, t_max, title):
    W, H, L, R, T, B = 760, 360, 60, 20, 40, 50
    pw, ph = W - L - R, H - T - B
    x = lambda tt: L + pw * tt / t_max
    y = lambda vv: T + ph * (1 - vv / 5.5)
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" font-family="sans-serif" font-size="12">',
         '<rect width="100%" height="100%" fill="white"/>',
         f'<text x="{L}" y="22" font-size="14" font-weight="bold">{title}</text>']
    for vv in range(0, 6):
        o.append(f'<line x1="{L}" y1="{y(vv):.1f}" x2="{W-R}" y2="{y(vv):.1f}" stroke="#ddd"/>'
                 f'<text x="{L-8}" y="{y(vv)+4:.1f}" text-anchor="end">{vv} V</text>')
    step = 5e-6
    n = int(t_max / step)
    for i in range(n + 1):
        tt = i * step
        o.append(f'<line x1="{x(tt):.1f}" y1="{T}" x2="{x(tt):.1f}" y2="{T+ph}" stroke="#eee"/>'
                 f'<text x="{x(tt):.1f}" y="{T+ph+16}" text-anchor="middle">{tt*1e6:.0f}</text>')
    o.append(f'<text x="{L+pw/2}" y="{H-10}" text-anchor="middle">time [µs] (latch at 10 µs)</text>')
    for lvl, lab in ((VCC_MIN, "A3144 min 4.5 V"), (VIH, "ESP32 VIH"), (VIL, "ESP32 VIL")):
        o.append(f'<line x1="{L}" y1="{y(lvl):.1f}" x2="{W-R}" y2="{y(lvl):.1f}" stroke="#999" stroke-dasharray="4 3"/>'
                 f'<text x="{W-R-4}" y="{y(lvl)-3:.1f}" text-anchor="end" fill="#666" font-size="10">{lab}</text>')
    for i, (name, v, col) in enumerate(series):
        pts = " ".join(f"{x(tt):.1f},{y(vv):.1f}" for tt, vv in zip(t, v) if tt <= t_max)
        o.append(f'<polyline points="{pts}" fill="none" stroke="{col}" stroke-width="2"/>')
        o.append(f'<rect x="{L+10+i*190}" y="{T+6}" width="14" height="4" fill="{col}"/>'
                 f'<text x="{L+30+i*190}" y="{T+12}">{name}</text>')
    o.append("</svg>")
    with open(path, "w") as f:
        f.write("\n".join(o))


def main():
    sp = Spice(LIB)
    ok = True
    print("== DC: active column (595 output low) / inactive column (595 output high)")
    print(f"{'VDD':>5} {'Isens':>6} {'Ro595':>6} {'T':>4} | {'Vcol':>6} {'Vce':>6} {'Ic':>7} {'Ib':>6} {'beta':>5} | {'Voff':>6}")
    for vdd in (4.75, 5.0, 5.25):
        for isens, ro, temp in ((4.4e-3, 50, 25), (9e-3, 110, 25), (9e-3, 110, 0)):
            r = dc_case(sp, vdd, isens, ro, temp)
            flag = "" if r["vcol"] >= VCC_MIN and r["voff"] < 0.1 else "  <-- FAIL"
            ok &= not flag
            print(f"{vdd:5.2f} {r['isens_mA']:4.1f}mA {ro:5d}Ω {temp:3d}° | {r['vcol']:5.3f}V {r['vce']*1e3:4.0f}mV "
                  f"{r['ic_mA']:5.1f}mA {r['ib_mA']:4.2f}mA {r['beta_forced']:5.1f} | {r['voff']*1e3:4.2f}mV{flag}")

    print("\n== Transient: latch switches column 1 off and column 2 on at t = 10 us (worst case: 4.75 V, 9 mA sensors, Ro595 110 Ω)")
    t0, t_read = 10e-6, 110e-6
    cases = [("row high -> low (magnet only on new column)", False, True),
             ("row low -> high (magnet only on old column)", True, False),
             ("row stays low (magnet on both)", True, True)]
    for ileak in (0.0, 10e-6):
        for name, mo, mn in cases:
            t, c1, c2, row = tran_case(sp, mo, mn, ileak)
            t_on = cross(t, c2, VCC_MIN, True, t0)
            t_off = cross(t, c1, 1.0, False, t0)
            want_low = mn
            v_read = value_at(t, row, t_read)
            settle_level = VIL if want_low else VIH
            t_set = last_cross(t, row, settle_level, t0)
            valid = (v_read <= VIL) if want_low else (v_read >= VIH)
            ok &= valid and t_on is not None
            ts = f"{(t_set - t0)*1e6:6.2f} µs" if t_set else "   n/a  "
            print(f"  leak {ileak*1e6:4.0f} µA | {name:44s} | new col ≥4.5 V after {(t_on - t0)*1e6:5.2f} µs, "
                  f"old col <1 V after {(t_off - t0)*1e6:5.2f} µs, row settled after {ts}, "
                  f"row at read (100 µs) = {v_read:4.2f} V {'OK' if valid else 'FAIL'}")
            if ileak and mo and not mn:
                svg_plot(os.path.join(HERE, "matrix_scan_step.svg"), t,
                         [("old column (Q1 collector)", c1, "#d62728"), ("new column (Q2 collector)", c2, "#1f77b4"),
                          ("row line (magnet on old column)", row, "#2ca02c")],
                         30e-6, "Scan step: column switch at 10 µs, worst case (4.75 V, 9 mA/sensor, 10 µA leak)")
    print("\nRESULT:", "ALL CHECKS PASSED" if ok else "SOME CHECKS FAILED")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
