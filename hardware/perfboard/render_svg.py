"""Render the perfboard layout from design.py as SVG: component side and solder side (mirrored)."""
from design import *

P = 25.4          # px per 2.54 mm pitch (10 px/mm)
M = 60            # outer margin px
BX = 5.8 * 10     # board margin from first hole (mm*10)
BY = 8.0 * 10
W = int(2 * M + 2 * BX + (COLS - 1) * P)
H = int(2 * M + 2 * BY + (ROWS - 1) * P) + 40

NET_COLOR = {"+5V": "#d62728", "GND": "#222222", "+3V3": "#ff7f0e"}
SIG_COLORS = ["#1f77b4", "#2ca02c", "#9467bd", "#8c564b", "#e377c2", "#17becf", "#bcbd22", "#7f7f7f"]

def color(net):
    if net in NET_COLOR: return NET_COLOR[net]
    if net.startswith("Q") or net.startswith("COL"): return SIG_COLORS[int(net[1:] if net.startswith("Q") and net[1:].isdigit() else "QABCDEFGH".index(net[1]) if net.startswith("Q") else net[3:]) % 8]
    return {"LED_3V3": "#17becf", "LED_5V": "#17becf", "LED_DIN": "#17becf",
            "SER_3V3": "#2ca02c", "SER": "#2ca02c",
            "SRCLK_3V3": "#9467bd", "SRCLK": "#9467bd",
            "RCLK_3V3": "#8c564b", "RCLK": "#8c564b"}.get(net, "#1f77b4")

def render(mirror):
    def X(x): return M + BX + ((COLS - 1 - x) if mirror else x) * P
    def Y(y): return M + BY + y * P + 40
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" font-family="Helvetica,Arial,sans-serif">',
         f'<rect width="{W}" height="{H}" fill="white"/>']
    title = "Solder side (mirrored, as seen when soldering)" if mirror else "Component side"
    o.append(f'<text x="{W/2}" y="34" font-size="24" text-anchor="middle" font-weight="bold">OpenChess perfboard 24 x 30 holes (A–X, 1–30) – {title}</text>')
    # board
    o.append(f'<rect x="{M}" y="{M+40}" width="{W-2*M}" height="{H-2*M-40}" rx="12" fill="#cfe8c4" stroke="#6a8f5c" stroke-width="2"/>')
    # coordinates
    for x in range(COLS):
        o.append(f'<text x="{X(x)}" y="{M+40+22}" font-size="11" text-anchor="middle" fill="#557">{chr(65 + x)}</text>')
    for y in range(ROWS):
        o.append(f'<text x="{M+14}" y="{Y(y)+4}" font-size="11" text-anchor="middle" fill="#557">{y + 1}</text>')
    # holes
    for x in range(COLS):
        for y in range(ROWS):
            o.append(f'<circle cx="{X(x)}" cy="{Y(y)}" r="6" fill="#e9d8a6" stroke="#b89b5e" stroke-width="1.5"/><circle cx="{X(x)}" cy="{Y(y)}" r="2.6" fill="#fff"/>')

    def part_outlines(alpha):
        g = [f'<g opacity="{alpha}">']
        for ref, p in PARTS.items():
            pts = list(p["pins"].values())
            xs = [X(a) for a, b in pts]; ys = [Y(b) for a, b in pts]
            x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
            k = p["kind"]
            if k == "esp32":
                cx = (x0 + x1) / 2; cy = (y0 + y1) / 2
                w = 20.3 * P; h = 11.1 * P
                g.append(f'<rect x="{cx-w/2}" y="{cy-h/2}" width="{w}" height="{h}" rx="6" fill="#203040" fill-opacity="0.85" stroke="#000"/>')
                usb_x = (cx - w/2 - 6) if not mirror else (cx + w/2 - 18)
                g.append(f'<rect x="{usb_x}" y="{cy-11}" width="24" height="22" fill="#aaa" stroke="#555"/>')
                g.append(f'<text x="{cx}" y="{cy+6}" font-size="20" fill="white" text-anchor="middle">ESP32 DevKit (30 pin) – USB</text>')
                for pin, (a, b) in p["pins"].items():
                    ty = Y(b) + (-12 if b == 1 else 20)
                    g.append(f'<text x="{X(a)}" y="{ty}" font-size="9.5" fill="white" text-anchor="middle">{pin.replace("GND1","GND").replace("GND2","GND")}</text>')
            elif k == "dip":
                g.append(f'<rect x="{x0-12}" y="{y0+8}" width="{x1-x0+24}" height="{y1-y0-16}" rx="3" fill="#333" stroke="#000"/>')
                nx = x0 - 12 if not mirror else x1 + 12
                g.append(f'<circle cx="{nx}" cy="{(y0+y1)/2}" r="7" fill="#cfe8c4"/>')
                g.append(f'<text x="{(x0+x1)/2}" y="{(y0+y1)/2+6}" font-size="16" fill="white" text-anchor="middle">{ref} {p["value"]}</text>')
                for pin, (a, b) in p["pins"].items():
                    g.append(f'<text x="{X(a)}" y="{Y(b)+(-9 if b == min(q[1] for q in pts) else 17)}" font-size="9" text-anchor="middle" fill="#000">{pin}</text>')
            elif k == "to92":
                fy = Y(pts[0][1]); cx = (x0 + x1) / 2
                g.append(f'<path d="M {cx-24} {fy+9} L {cx+24} {fy+9} A 24 28 0 0 0 {cx-24} {fy+9} Z" fill="#111" fill-opacity="0.8"/>')
                g.append(f'<text x="{cx}" y="{fy-8}" font-size="10" fill="white" text-anchor="middle">{ref}</text>')
                for pin, (a, b) in p["pins"].items():
                    g.append(f'<text x="{X(a)}" y="{Y(b)+17}" font-size="9" text-anchor="middle">{pin}</text>')
            elif k == "res_v":
                cx = xs[0]; ya, yb = min(ys), max(ys)
                g.append(f'<line x1="{cx}" y1="{ya}" x2="{cx}" y2="{yb}" stroke="#888" stroke-width="2"/>')
                g.append(f'<rect x="{cx-9}" y="{ya+12}" width="18" height="{yb-ya-24}" rx="6" fill="#d9c29a" stroke="#7a5"/>')
                g.append(f'<text x="{cx+12}" y="{(ya+yb)/2}" font-size="10" transform="rotate(90 {cx+12} {(ya+yb)/2})" text-anchor="middle">{ref} {p["value"]}</text>')
            elif k == "cap":
                g.append(f'<rect x="{x0-8}" y="{y0-8}" width="{x1-x0+16}" height="16" rx="7" fill="#e8a33d" stroke="#a60"/>')
                g.append(f'<text x="{(x0+x1)/2}" y="{y0-11}" font-size="10" text-anchor="middle">{ref}</text>')
            elif k == "cap_el":
                # lying electrolytic, body towards +x (component view)
                lx = X(pts[0][0]); cy = (y0 + y1) / 2
                bw, bh = 5.2 * P, 3.15 * P
                bx = lx + 8 if not mirror else lx - 8 - bw
                g.append(f'<rect x="{bx}" y="{cy-bh/2}" width="{bw}" height="{bh}" rx="10" fill="#2b4a8a" fill-opacity="0.75" stroke="#123"/>')
                g.append(f'<text x="{bx+bw/2}" y="{cy+5}" font-size="13" fill="white" text-anchor="middle">C1 1000µF (lying)</text>')
                for pin, (a, b) in p["pins"].items():
                    g.append(f'<text x="{X(a)+(-14 if not mirror else 14)}" y="{Y(b)+4}" font-size="12" text-anchor="middle" font-weight="bold">{pin}</text>')
            elif k == "xh":
                g.append(f'<rect x="{x0-10}" y="{y0-16}" width="{(x1-x0)+46 if not mirror else (x1-x0)+20}" height="{y1-y0+32}" transform="translate({0 if not mirror else -26},0)" fill="#f4f4f4" stroke="#999"/>')
                lab = {"J2": ["GND", "+5V"], "J3": ["+5V", "GND", "DIN"]}[ref]
                for i, (pin, (a, b)) in enumerate(sorted(p["pins"].items())):
                    tx = X(a) + (22 if not mirror else -22)
                    g.append(f'<text x="{tx}" y="{Y(b)+4}" font-size="10" text-anchor="middle">{lab[i]}</text>')
                g.append(f'<text x="{X(x0 if not mirror else x0)}" y="{y0-20}" font-size="11" text-anchor="middle" font-weight="bold">{ref}</text>')
        g.append('</g>')
        return g

    if not mirror:
        o += part_outlines(1.0)

    # bridges and buses (bare)
    for a, b in BRIDGES:
        o.append(f'<line x1="{X(a[0])}" y1="{Y(a[1])}" x2="{X(b[0])}" y2="{Y(b[1])}" stroke="#9aa0a6" stroke-width="{7 if mirror else 4}" stroke-linecap="round" opacity="{1 if mirror else 0.55}"/>')
    for name, holes in BUSES:
        a, b = holes[0], holes[-1]
        o.append(f'<line x1="{X(a[0])}" y1="{Y(a[1])}" x2="{X(b[0])}" y2="{Y(b[1])}" stroke="{color(name)}" stroke-width="{6 if mirror else 3}" stroke-linecap="round" opacity="{0.9 if mirror else 0.45}"/>')
        for h in holes:
            o.append(f'<circle cx="{X(h[0])}" cy="{Y(h[1])}" r="5" fill="{color(name)}" opacity="0.9"/>')
    # insulated wires: manhattan route, vertical first
    for i, (name, pts) in enumerate(WIRES):
        (ax, ay), (bx, by) = pts[0], pts[-1]
        off = ((i % 5) - 2) * 3
        xa, ya, xb, yb = X(ax), Y(ay), X(bx), Y(by)
        d = f'M {xa} {ya} L {xa+off} {ya+ (6 if yb > ya else -6)} L {xa+off} {yb+off} L {xb} {yb+off} L {xb} {yb}'
        o.append(f'<path d="{d}" fill="none" stroke="{color(name)}" stroke-width="{3.2 if mirror else 2}" stroke-linejoin="round" opacity="{0.95 if mirror else 0.6}" stroke-dasharray="{"" if mirror else "6 4"}"/>')
        for (hx, hy) in (pts[0], pts[-1]):
            o.append(f'<circle cx="{X(hx)}" cy="{Y(hy)}" r="4" fill="{color(name)}"/>')

    if mirror:
        o += part_outlines(0.18)
    # pads
    for name, (x, y) in PADS.items():
        o.append(f'<rect x="{X(x)-9}" y="{Y(y)-9}" width="18" height="18" fill="white" fill-opacity="0.85" stroke="#c00" stroke-width="2.5"/>')
        num = "G" if name.startswith("GND") else name[-1]
        o.append(f'<text x="{X(x)}" y="{Y(y)+4}" font-size="11" fill="#c00" text-anchor="middle" font-weight="bold">{num}</text>')
    rx = X(19) if not mirror else X(19) - 0
    o.append(f'<text x="{X(19)}" y="{Y(12)+4}" font-size="12" fill="#c00" font-weight="bold" text-anchor="{"start" if not mirror else "end"}">◀ ROW pads 1–8</text>')
    o.append(f'<text x="{X(12)}" y="{Y(26)+24+P*0}" font-size="0">.</text>')
    o.append(f'<text x="{(X(0)+X(23))/2}" y="{Y(29)+30}" font-size="12" fill="#c00" font-weight="bold" text-anchor="middle">COL pads 1–8 (row 27) · G (right, next to J3) = GND pad for the plastic-PCB ground</text>')
    # legend
    ly = H - 30
    legend = [("#9aa0a6", "solder bridge / bare wire"), ("#d62728", "+5V"), ("#222222", "GND"), ("#ff7f0e", "+3V3"),
              ("#17becf", "LED data"), ("#2ca02c", "SER"), ("#9467bd", "SRCLK"), ("#8c564b", "RCLK"), ("#c00", "□ wire pad to plastic PCB")]
    lx = M
    for c, t in legend:
        o.append(f'<line x1="{lx}" y1="{ly}" x2="{lx+24}" y2="{ly}" stroke="{c}" stroke-width="5"/><text x="{lx+28}" y="{ly+4}" font-size="11">{t}</text>')
        lx += 28 + 6.0 * len(t) + 10
    o.append('</svg>')
    return "\n".join(o)

if __name__ == "__main__":
    open("perfboard_component_side.svg", "w").write(render(False))
    open("perfboard_solder_side.svg", "w").write(render(True))
    print("written")
