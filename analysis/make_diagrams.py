"""Draw the circuit and layout diagrams (SVG).   python3 analysis/make_diagrams.py

Every wire here is also a row in hardware/README.md. If the two disagree, trust the table.
"""
import pathlib
OUT = pathlib.Path(__file__).resolve().parent.parent / "images"
INK, SOFT, PAPER, BOARD = "#191919", "#666666", "#ffffff", "#f3f1ea"
C = dict(sig="#257de0", echo="#008a80", pwr="#cc3333", v5="#c45a10", ir="#8a6500", enc="#6a4ce2", servo="#b03a78", mot="#8a5a2b", bgnd="#5b6b80", gnd=INK)

class Svg:
    def __init__(s, w, h, title):
        s.w, s.h, s.e = w, h, [f'<title>{title}</title><rect width="{w}" height="{h}" fill="{PAPER}"/>']
    def wire(s, d, c): s.e.append(f'<path d="{d}" fill="none" stroke="{C.get(c, c)}" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"/>')
    def dot(s, x, y): s.e.append(f'<circle cx="{x}" cy="{y}" r="4.6" fill="{INK}"/>')
    def text(s, x, y, t, size=13, anchor="start", color=INK, bold=False, mono=True):
        fam = "Menlo,Consolas,monospace" if mono else "Helvetica Neue,Arial,sans-serif"
        weight = 700 if bold else 400
        s.e.append(f'<text x="{x}" y="{y}" font-family="{fam}" font-size="{size}" text-anchor="{anchor}" fill="{color}" font-weight="{weight}">{t}</text>')
    def box(s, x, y, w, h, fill=BOARD, stroke=INK, r=8): s.e.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{stroke}" stroke-width="1.6"/>')
    def res(s, x, y, label, vert=False):           # centred on x, y
        w, h = (18, 46) if vert else (54, 18)
        s.box(x - w / 2, y - h / 2, w, h, "#ead9ac", INK, 5)
        if vert: s.text(x + 15, y + 5, label, 12)
        else: s.text(x, y - 15, label, 12, "middle")
    def gnd(s, x, y, kind="gnd"):                    # Pico ground = flat bars, battery ground = open triangle
        c = C[kind]
        if kind == "gnd":
            for i, w in enumerate((12, 8, 4)): s.e.append(f'<path d="M{x-w} {y+i*5}H{x+w}" stroke="{c}" stroke-width="2.4"/>')
        else: s.e.append(f'<path d="M{x-11} {y}H{x+11}L{x} {y+14}Z" fill="{PAPER}" stroke="{c}" stroke-width="2.4" stroke-linejoin="round"/>')
    def flag(s, x, y, t, c): s.e.append(f'<path d="M{x-14} {y}H{x+14}" stroke="{C[c]}" stroke-width="3"/>'); s.text(x, y - 7, t, 12, "middle", C[c], True)
    def pin(s, x, y): s.e.append(f'<rect x="{x-5}" y="{y-5}" width="10" height="10" fill="#d9a928" stroke="{INK}" stroke-width="1"/>')
    def save(s, name):
        (OUT / name).write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {s.w} {s.h}" width="{s.w}" height="{s.h}">' + "\n".join(s.e) + "</svg>\n"); print("images/" + name)

def motor_drive():
    s = Svg(1240, 860, "Motor drive circuit: Pico, four 4N25 optocouplers, L298N and two motors")
    s.text(40, 42, "Motor drive", 22, bold=True, mono=False)
    s.text(40, 66, "Only light crosses the dashed line. The Pico side and the 12 V side never share a ground.", 14, color=SOFT, mono=False)
    Y = [170, 330, 490, 650]; names = [("GP21", "IN1"), ("GP20", "IN2"), ("GP19", "IN3"), ("GP18", "IN4")]
    s.box(40, 110, 150, 620); s.text(115, 415, "Raspberry Pi", 15, "middle", bold=True); s.text(115, 435, "Pico H", 15, "middle", bold=True)
    s.box(910, 110, 150, 620); s.text(975, 340, "L298N", 16, "middle", bold=True); s.text(975, 362, "HW-095 board", 12, "middle", SOFT); s.text(975, 462, "ENA, ENB and", 12, "middle", SOFT); s.text(975, 478, "5V-EN caps on", 12, "middle", SOFT)
    s.e.append(f'<path d="M480 92V760" stroke="{SOFT}" stroke-width="2" stroke-dasharray="7 7"/>')
    s.text(464, 786, "Pico side", 14, "end", SOFT, True, False); s.text(496, 786, "12 V battery side", 14, "start", SOFT, True, False)
    for i, (y, (gp, inp)) in enumerate(zip(Y, names)):
        s.e.append(f'<rect x="430" y="{y-58}" width="100" height="22" fill="{PAPER}"/>'); s.box(400, y - 34, 160, 104, "#ffffff", INK, 6); s.text(480, y - 44, f"4N25 #{i+1}", 13, "middle", bold=True)
        s.pin(190, y); s.text(178, y + 5, gp, 13, "end"); s.wire(f"M195 {y}H283", "sig"); s.res(310, y, "220 Ω"); s.wire(f"M337 {y}H430V{y+14}", "sig"); s.text(392, y - 7, "1", 11, "end", SOFT)
        # LED
        s.e.append(f'<path d="M418 {y+14}H442L430 {y+32}Z" fill="{INK}"/><path d="M418 {y+34}H442" stroke="{INK}" stroke-width="2.6"/>')
        s.wire(f"M430 {y+34}V{y+52}H366V{y+74}", "gnd"); s.text(392, y + 47, "2", 11, "end", SOFT); s.gnd(366, y + 76)
        for k in (0, 11): s.e.append(f'<path d="M453 {y+18+k}h22m-6 -4l6 4l-6 4" fill="none" stroke="{C["v5"]}" stroke-width="1.8"/>')
        # transistor
        s.e.append(f'<path d="M500 {y+6}V{y+42}" stroke="{INK}" stroke-width="3.4"/><path d="M500 {y+16}L528 {y}M500 {y+32}L528 {y+50}" stroke="{INK}" stroke-width="2.4"/><path d="M528 {y+50}l-11 -2l6 -8z" fill="{INK}"/>')
        s.wire(f"M528 {y}H650V{y-20}", "v5"); s.flag(650, y - 22, "5 V from L298N", "v5"); s.text(568, y - 7, "5", 11, "start", SOFT)
        s.wire(f"M528 {y+50}H905", "sig"); s.text(568, y + 44, "4", 11, "start", SOFT); s.pin(910, y + 50); s.text(922, y + 55, inp, 13)
        s.dot(790, y + 50); s.wire(f"M790 {y+50}V{y+60}", "bgnd"); s.res(790, y + 83, "10 kΩ", True); s.wire(f"M790 {y+106}V{y+112}", "bgnd"); s.gnd(790, y + 112, "bgnd")
    for y, a, b, n in ((250, "OUT1", "OUT2", "LEFT"), (560, "OUT3", "OUT4", "RIGHT")):
        s.e.append(f'<circle cx="1165" cy="{y}" r="42" fill="{BOARD}" stroke="{INK}" stroke-width="1.6"/>'); s.text(1165, y - 2, n, 13, "middle", bold=True); s.text(1165, y + 15, "motor", 12, "middle")
        for dy, t in ((-20, a), (20, b)): s.pin(1060, y + dy); s.text(1048, y + dy + 5, t, 13, "end"); s.wire(f"M1065 {y+dy}H1127", "mot")
    s.pin(1060, 405); s.text(1048, 410, "5V", 13, "end"); s.wire("M1065 405H1110V390", "v5"); s.flag(1110, 388, "", "v5"); s.text(1132, 392, "to the 4N25s", 12, "start", C["v5"], True)
    s.box(910, 780, 150, 54); s.text(985, 802, "12 V battery", 13, "middle", bold=True); s.text(944, 822, "+", 15, "middle", C["pwr"], True); s.text(1026, 822, "−", 15, "middle", bold=True)
    s.pin(944, 730); s.text(944, 718, "12V", 12, "middle"); s.wire("M944 735V780", "pwr"); s.pin(1026, 730); s.text(1026, 718, "GND", 12, "middle"); s.wire("M1026 735V780", "bgnd"); s.dot(1026, 757); s.wire("M1026 757H1090V768", "bgnd"); s.gnd(1090, 768, "bgnd")
    s.pin(115, 730); s.text(115, 718, "GND", 12, "middle"); s.wire("M115 735V752", "gnd"); s.gnd(115, 754)
    s.gnd(60, 826); s.text(84, 836, "Pico ground", 13); s.gnd(212, 824, "bgnd"); s.text(236, 836, "battery ground", 13); s.dot(382, 831); s.text(396, 836, "connected", 13)
    s.save("circuit_motor_drive.svg")

def sensors():
    s = Svg(1240, 1010, "Sensor circuit: Pico, four sonars, two infrared sensors, two encoders, servo and power")
    s.text(40, 42, "Sensors, servo and power", 22, bold=True, mono=False)
    s.text(40, 66, "Everything here is on the Pico side. Matching symbols are joined: every VSYS bar is one rail, every ground is Pico ground.", 14, color=SOFT, mono=False)
    s.box(560, 110, 160, 850); s.text(640, 738, "Raspberry Pi", 15, "middle", bold=True); s.text(640, 758, "Pico H", 15, "middle", bold=True)
    for i, (n, t, e) in enumerate((("LEFT", "GP17", "GP16"), ("FRONT", "GP28", "GP22"), ("FRONT 2", "GP3", "GP4"), ("RIGHT", "GP27", "GP26"))):
        y = 165 + i * 215
        s.box(100, y - 40, 150, 130, "#e6eef7"); s.text(175, y + 14, n, 14, "middle", bold=True); s.text(175, y + 32, "HC-SR04", 12, "middle", SOFT)
        s.text(238, y - 15, "TRIG", 12, "end"); s.pin(250, y - 20); s.wire(f"M255 {y-20}H555", "sig"); s.pin(560, y - 20); s.text(572, y - 15, t, 13)
        s.text(238, y + 65, "ECHO", 12, "end"); s.pin(250, y + 60); s.wire(f"M255 {y+60}H323", "echo"); s.res(350, y + 60, "1 kΩ"); s.wire(f"M377 {y+60}H555", "echo"); s.pin(560, y + 60); s.text(572, y + 65, e, 13)
        s.dot(450, y + 60); s.wire(f"M450 {y+60}V{y+74}", "gnd"); s.res(450, y + 97, "2 kΩ", True); s.wire(f"M450 {y+120}V{y+128}", "gnd"); s.gnd(450, y + 130)
        s.text(112, y - 15, "VCC", 12); s.pin(100, y - 20); s.wire(f"M95 {y-20}H60V{y-32}", "pwr"); s.flag(60, y - 34, "VSYS", "pwr")
        s.text(112, y + 65, "GND", 12); s.pin(100, y + 60); s.wire(f"M95 {y+60}H60V{y+74}", "gnd"); s.gnd(60, y + 76)
    def module(y, name, sub, sigs, vcc, col, h):
        s.box(960, y, 170, h, BOARD); s.text(1045, y + h / 2, name, 13, "middle", bold=True); s.text(1045, y + h / 2 + 17, sub, 12, "middle", SOFT)
        for k, (lab, gp) in enumerate(sigs):
            yy = y + 24 + k * (h - 48 if len(sigs) > 1 else 0) if len(sigs) > 1 else y + h / 2
            s.pin(960, yy); s.wire(f"M955 {yy}H725", col); s.pin(720, yy); s.text(708, yy + 5, gp, 13, "end"); s.text(860, yy - 8, lab, 12, "middle", SOFT)
        s.pin(1130, y + 22); s.wire(f"M1135 {y+22}H1176V{y+12}", "pwr"); s.flag(1176, y + 10, vcc, "pwr")
        s.pin(1130, y + h - 22); s.wire(f"M1135 {y+h-22}H1176V{y+h-12}", "gnd"); s.gnd(1176, y + h - 10)
    module(120, "LEFT infrared", "line sensor", [("OUT", "GP6")], "3V3", "ir", 80)
    module(240, "RIGHT infrared", "line sensor", [("OUT", "GP2")], "3V3", "ir", 80)
    module(360, "LEFT encoder", "on the motor", [("C1", "GP10"), ("C2", "GP11")], "3V3", "enc", 100)
    module(500, "RIGHT encoder", "on the motor", [("C1", "GP15"), ("C2", "GP14")], "3V3", "enc", 100)
    module(640, "Drop servo", "SG90", [("signal", "GP7")], "VSYS", "servo", 80)
    s.box(960, 790, 170, 90, "#f7e8b8"); s.text(1055, 834, "3 × 1.5 V cells", 13, "middle", bold=True); s.text(1055, 852, "off when USB is in", 11, "middle", SOFT)
    s.pin(960, 812); s.text(974, 817, "+", 14); s.wire("M955 812H725", "pwr"); s.pin(720, 812); s.text(708, 817, "VSYS", 13, "end"); s.dot(840, 812); s.wire("M840 812V794", "pwr"); s.flag(840, 792, "VSYS", "pwr")
    s.pin(960, 858); s.text(974, 863, "−", 14); s.wire("M955 858H725", "gnd"); s.pin(720, 858); s.text(708, 863, "GND", 13, "end"); s.dot(840, 858); s.wire("M840 858V874", "gnd"); s.gnd(840, 876)
    s.pin(720, 925); s.text(708, 930, "3V3 out", 13, "end"); s.wire("M725 925H790V917", "pwr"); s.flag(790, 915, "3V3", "pwr")
    s.dot(960, 948); s.text(974, 953, "connected", 13)
    s.save("circuit_sensors.svg")

def layout():
    """Robot from above, 14 px per cm. Distances are the constants in the firmware."""
    s = Svg(1000, 600, "Robot seen from above with the distances used in the code"); k = 17; cx, cy = 330, 490
    P = lambda r, f: (cx + r * k, cy - f * k)
    s.text(40, 42, "The robot from above", 22, bold=True, mono=False); s.text(40, 66, "Every position is measured from the point midway between the wheels.", 14, color=SOFT, mono=False)
    x, y = P(-9.5, 18); s.box(x, y, 19 * k, 22 * k, BOARD)
    for sx in (-1, 1):
        x, y = P(sx * 10.9, 3.3); s.box(x - 14, y, 28, 6.6 * k, "#333333")
    x0, y0 = P(-10, 0); x1, _ = P(10, 0); s.e.append(f'<path d="M{x0} {y0}H{x1}" stroke="{SOFT}" stroke-width="1.4" stroke-dasharray="5 5"/>')
    for r, n in ((-5, "FRONT 2"), (5, "FRONT")):
        x, y = P(r, 18); s.box(x - 32, y - 14, 64, 24, "#cfe0f3"); s.text(x, y + 28, n, 12, "middle"); s.e.append(f'<path d="M{x} {y-18}L{x-30} {y-70}H{x+30}Z" fill="#257de0" opacity=".13"/>')
    for sx, n in ((-1, "LEFT"), (1, "RIGHT")):
        x, y = P(sx * 9.5, 6); s.box(x - 10, y - 26, 20, 52, "#cfe0f3"); s.text(x - sx * 18, y + 4, n, 12, "end" if sx > 0 else "start"); s.e.append(f'<path d="M{x+sx*12} {y}L{x+sx*62} {y-28}V{y+28}Z" fill="#257de0" opacity=".13"/>')
    for r in (-.75, .75):
        x, y = P(r, 16); s.e.append(f'<circle cx="{x}" cy="{y}" r="7" fill="{C["ir"]}"/>')
    x, y = P(0, 16); s.text(x, y + 24, "2 × IR", 12, "middle")
    s.dot(cx, cy); s.text(cx, cy + 22, "centre (0, 0)", 12, "middle")
    x, y = P(8, 15.5); s.e.append(f'<path d="M{x-8} {y}h16M{x} {y-8}v16" stroke="#d1322f" stroke-width="3"/>')
    s.wire(f"M{x+10} {y}H600", "#d1322f"); s.text(608, y + 5, "drop point: 15.5 ahead, 8 right", 13)
    for yy, t in ((P(0, 18)[1], "front sonars: 18 ahead, 10 apart"), (P(0, 6)[1], "side sonars: 9.5 from the centre")): s.text(608, yy - 4 if "front" in t else yy + 5, t, 13)
    s.text(608, P(0, 16)[1] + 62, "IR pair: 16 ahead, about 1.5 apart", 13); s.text(608, cy + 5, "wheels: 7.06 diameter, 20.2 effective track", 13)
    s.text(608, cy + 60, "All distances in cm. The sonar positions along", 13, color=SOFT, mono=False); s.text(608, cy + 78, "the front and sides are drawn approximately.", 13, color=SOFT, mono=False)
    s.save("robot_layout.svg")

motor_drive(); sensors(); layout()
