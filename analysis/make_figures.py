"""Rebuild every graph in the README from the CSV files in data/.   python3 analysis/make_figures.py"""
import csv, math, pathlib
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon

ROOT = pathlib.Path(__file__).resolve().parent.parent
DATA, OUT = ROOT / "data", ROOT / "images"
INK, SOFT, GRID = "#191919", "#666666", "#e6e6e6"
BLUE, ORANGE, AQUA, YELLOW = "#257de0", "#f47230", "#00b894", "#f2a600"
COUNTS_PER_CM = 1339.1 / (math.pi * 7.06)

plt.rcParams.update({"font.family": ["Helvetica Neue", "Arial", "DejaVu Sans"], "font.size": 11, "text.color": INK,
    "axes.edgecolor": "#bdbdbd", "axes.labelcolor": SOFT, "xtick.color": SOFT, "ytick.color": SOFT,
    "axes.spines.top": False, "axes.spines.right": False, "axes.grid": True, "grid.color": GRID,
    "axes.axisbelow": True, "axes.titlelocation": "left", "axes.titlesize": 13, "axes.titleweight": "bold",
    "axes.titlepad": 12, "savefig.dpi": 180, "legend.frameon": False})

def rows(name):
    with open(DATA / name) as f:
        return list(csv.DictReader(f))

def save(fig, name):
    fig.savefig(OUT / name, bbox_inches="tight", pad_inches=0.25, facecolor="white")
    plt.close(fig); print("images/" + name)

def scan_on_field():
    """The 27 Nov 19:55 scan drawn on the measured field, from the tape-measured start position."""
    W, SIDE, OFFSET = 119.3, 52.5, 17.5          # pocket width, side wall length, centre -> front sonar as set that day (cm)
    tx, ty, heading = 34.4, 25.7, 270.0          # start by tape: facing the left wall
    ex, ey = 35.5, 23.7                          # what the robot worked out
    px, py = [], []
    for r in rows("scan_360.csv"):
        a = math.radians(heading + float(r["bin_start_deg_clockwise_from_start_heading"]) + 5)
        d = float(r["nearest_reading_cm"]) + OFFSET
        px.append(tx + d * math.sin(a)); py.append(ty + d * math.cos(a))
    fig, ax = plt.subplots(figsize=(7.4, 7))
    ax.plot([0, 0, W, W], [SIDE, 0, 0, SIDE], color=INK, lw=4, solid_capstyle="butt", solid_joinstyle="miter")
    ax.plot([0, W], [SIDE, SIDE], color="#9a9a9a", lw=1, ls=(0, (5, 4)))
    ax.scatter(px, py, s=46, color=BLUE, edgecolor="white", linewidth=1.2, zorder=4, label="Sonar echo (nearest in each 10°)")
    ax.scatter([tx], [ty], s=120, marker="o", facecolor="white", edgecolor=INK, linewidth=2, zorder=5, label="Start position by tape")
    ax.scatter([ex], [ey], s=110, marker="X", color=ORANGE, edgecolor="white", linewidth=1, zorder=6, label="Position the robot worked out")
    ax.scatter([61], [100], s=130, marker="*", color=INK, zorder=5); ax.text(65, 99, "T1 (61, 100)", fontsize=11)
    ax.text(W / 2 + 14, 3, "bottom wall, 119.3 cm", color=SOFT, ha="center"); ax.text(-10.5, 45, "left wall", color=SOFT, rotation=90, va="top")
    ax.text(W + 11, 45, "right wall", color=SOFT, rotation=90, va="top", ha="right")
    ax.text(84, 54, "side walls end here", color=SOFT, fontsize=10)
    ax.set(xlim=(-14, 134), ylim=(-12, 142), aspect="equal", xlabel="x, across the field (cm)", ylabel="y, up the field (cm)",
           title="One spin of the sonars finds the three walls")
    ax.legend(loc="upper left", fontsize=10)
    save(fig, "scan_on_field.png")

def full_runs():
    rs = [r for r in rows("full_runs.csv") if "scan" in r["sketch"] and r["at_t1_s"]]
    fig, ax = plt.subplots(figsize=(9.6, 4.1))
    names = ["Find position, drive to T1", "Find the line, turn onto it", "Follow the line", "Final turn and wall"]
    for i, r in enumerate(rs):
        t = [0] + [float(r[k]) for k in ("at_t1_s", "follow_start_s", "follow_end_s", "total_s")]
        ok = r["outcome"].startswith("touched")
        for j, c in enumerate((BLUE, ORANGE, AQUA, YELLOW)):
            ax.barh(i, t[j + 1] - t[j], left=t[j], color=c, height=0.56, edgecolor="white", linewidth=2, label=names[j] if i == 0 else None)
        ax.text(92, i, f"{t[4]:.1f} s" + ("" if ok else "\nlast wall missed"), va="center", fontsize=10.5)
    ax.axvline(90, color=INK, lw=1.2, ls=(0, (4, 3))); ax.text(90.6, -0.72, "90 s limit", fontsize=10, color=SOFT)
    ax.set_yticks(range(len(rs)), [f"Run {i+1}\n{r['time_ist']}" for i, r in enumerate(rs)], fontsize=9.5); ax.invert_yaxis()
    ax.grid(axis="y", visible=False); ax.set(xlim=(0, 106), xlabel="seconds from the start")
    ax.set_title("Where the time goes in a full run", pad=34)
    ax.legend(ncol=4, loc="lower left", bbox_to_anchor=(-0.01, 1.0), fontsize=9.5, handlelength=1, columnspacing=0.9)
    save(fig, "full_runs.png")

def square_ups():
    rs = rows("square_up_stops.csv")
    p = [float(r["predicted_deg"]) for r in rs]; s = [float(r["stopped_deg"]) for r in rs]
    near = sum(abs(a - b) <= 2.5 for a, b in zip(p, s))
    err = sorted(abs(a - b) for a, b in zip(p, s)); print(f"  square-ups: {near}/{len(rs)} within 2.5 deg, median {err[len(err)//2-1]:.2f}/{err[len(err)//2]:.2f}")
    fig, ax = plt.subplots(figsize=(6.2, 5.6))
    ax.fill_between([-36, 12], [-38.5, 9.5], [-33.5, 14.5], color="#eeeeee", zorder=0)
    ax.plot([-36, 12], [-36, 12], color="#9a9a9a", lw=1)
    ax.scatter(p, s, s=52, color=BLUE, edgecolor="white", linewidth=1.2, zorder=3)
    ax.annotate("Square was already behind it:\nthe fit needs 8 pairs over 8°", (1.0, -22.9), (-10, -33.5), fontsize=9.5, color=SOFT, arrowprops=dict(arrowstyle="-", color="#9a9a9a"))
    ax.text(-35, -8, "grey band: ±2.5°, accepted", color=SOFT, fontsize=9.5)
    ax.set(xlim=(-36, 12), ylim=(-36, 12), aspect="equal", xlabel="angle where the fit says the robot is square (°)", ylabel="angle where it stopped (°)",
           title="Braking on square: predicted and actual")
    save(fig, "square_up.png")

def straight():
    rs = rows("straight_1m.csv"); runs = {}
    for r in rs: runs.setdefault(r["time_ist"], []).append(r)
    fig, (a, b) = plt.subplots(1, 2, figsize=(10.4, 3.9)); fig.subplots_adjust(wspace=0.28)
    for t, c in (("27 Nov 18:02", BLUE), ("27 Nov 18:04", ORANGE)):
        x = [float(r["cm"]) for r in runs[t]]; y = [10 * float(r["heading_error_counts"]) / COUNTS_PER_CM for r in runs[t]]
        a.plot(x, y, color=c, lw=2, marker="o", ms=5.5, mec="white", label=t)
    a.axhline(0, color="#9a9a9a", lw=1); a.set(ylim=(-6, 6), xlabel="distance driven (cm)", ylabel="left wheel ahead of right (mm)", title="The wheels stay within 4 mm"); a.legend(fontsize=9.5, loc="upper right")
    r = runs["27 Nov 18:04"]; x = [float(q["cm"]) for q in r]
    for k, c, n in (("pwm_left", BLUE, "Left motor"), ("pwm_right", ORANGE, "Right motor")):
        y = [int(q[k]) for q in r]; b.plot(x, y, color=c, lw=2, marker="o", ms=5.5, mec="white"); b.text(x[-1] + 2, y[-1], n, va="center", fontsize=10)
    b.set(ylim=(0, 140), xlim=(5, 118), xlabel="distance driven (cm)", ylabel="PWM (0 to 255)", title="...with very different motor power")
    save(fig, "straight_1m.png")

def wheel_speed():
    rs = [r for r in rows("wheel_speed_control.csv") if r["test"] == "matched half"][1:]
    fig, ax = plt.subplots(figsize=(6.6, 3.7)); x = [int(r["sample"]) * 0.25 for r in rs]
    ax.axhline(442, color="#9a9a9a", lw=1, ls=(0, (4, 3))); ax.text(4.0, 448, "target 442", fontsize=9.5, color=SOFT, va="bottom", ha="right")
    for k, c, n in (("left_counts_s", BLUE, "Left"), ("right_counts_s", ORANGE, "Right")):
        ax.plot(x, [int(r[k]) for r in rs], color=c, lw=2, marker="o", ms=5, mec="white", label=n)
    ax.set(xlabel="seconds since the target changed (about)", ylabel="encoder counts per second", ylim=(340, 480), title="Speed control settles in about 1.5 s"); ax.legend(loc="lower right")
    save(fig, "wheel_speed.png")

def line_losses():
    rs = rows("line_lost_positions.csv"); ts = sorted({r["time_ist"] for r in rs})
    fig, ax = plt.subplots(figsize=(9.6, 2.7))
    for lo, hi, n in ((70, 91, "first bends"), (138, 150, "second bends"), (178, 194, "end corner")):
        ax.axvspan(lo, hi, color="#eeeeee", zorder=0); ax.text((lo + hi) / 2, -0.75, n, ha="center", fontsize=10, color=SOFT)
    for i, t in enumerate(ts):
        ax.plot([0, 193], [i, i], color="#bdbdbd", lw=2, zorder=1); x = [float(r["cm_along_line"]) for r in rs if r["time_ist"] == t]
        ax.scatter(x, [i] * len(x), s=62, color=BLUE, edgecolor="white", linewidth=1, zorder=3)
    ax.set_yticks(range(len(ts)), ts); ax.set(ylim=(len(ts) - 0.5, -1.05), xlim=(0, 200), xlabel="distance along the line from the encoders (cm)", title="Both logged tests lose the line at the same places"); ax.grid(axis="y", visible=False)
    save(fig, "line_lost.png")

for f in (scan_on_field, full_runs, square_ups, straight, wheel_speed, line_losses): f()
