#!/usr/bin/env python3
"""Finds the ChArUco board with the least black ink that calibrates well at one pose.

    pip install "opencv-python>=4.7"
    python3 tools/calc_cheapest_charuco.py --pose D455:4.2:20       # camera:distance m:yaw deg
    python3 tools/calc_cheapest_charuco.py --pose D455:4.2:20:10    # + pitch 10 deg
    python3 tools/calc_cheapest_charuco.py --pose D435i:5.5:30 --csv sizes.csv

- Layout from config: rows, columns, dictionary, marker/square ratio. Searches the square size.
- Each size: eval_charuco.evaluate at the pose.
- Pass: calibrate ok, every error at most its threshold. Hollow: also close to full.
- Tries full and each --shares hollow. Picks least black. --csv: every size tried.
- Placement never exact. Also try a worse pose: farther, less tilted. Then eval, then a real
  print in calibrate.
"""

import argparse
import csv
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import eval_charuco as ev  # noqa: E402
import gen_charuco as gen  # noqa: E402

DEFAULT_SHARES = "0.30,0.25,0.20"

# ---- Thresholds ----
# Pass: every error at most its threshold.
# Corner error, RMS.
RMS_THRESHOLD_PX = 0.3
# Extra corner error, hollow over full at the same size.
HOLLOW_THRESHOLD_PX = 0.02
# Camera rotation error.
ROTATION_THRESHOLD_DEG = 0.5
# Camera position error, % of distance. Depth and keypoint error grow with distance too.
POSITION_THRESHOLD_PERCENT = 1.0

# Search start: 3.4 px per marker bit, docs/charuco.md.
BIT_PX = 3.4
# Error names, as evaluate returns them.
LIMIT_NAMES = ("rms", "rotation", "position")


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--pose", type=ev.parse_pose, required=True, metavar="CAMERA:DISTANCE:YAW[:PITCH]",
                        help=ev.POSE_HELP)
    parser.add_argument("--config", type=Path, default=ev.DEFAULT_CONFIG,
                        help="board config (default config/calibration/charuco.json)")
    parser.add_argument("--thresholds", type=Path, default=ev.DEFAULT_THRESHOLDS,
                        help="calibrate's thresholds (default config/calibration/thresholds.json)")
    parser.add_argument("--shares", default=DEFAULT_SHARES,
                        help=f"hollow shares to try, comma separated (default {DEFAULT_SHARES})")
    parser.add_argument("--rms-threshold-px", type=float, default=RMS_THRESHOLD_PX,
                        help=f"most RMS corner error (default {RMS_THRESHOLD_PX})")
    parser.add_argument("--rotation-threshold-deg", type=float, default=ROTATION_THRESHOLD_DEG,
                        help=f"most camera rotation error (default {ROTATION_THRESHOLD_DEG})")
    parser.add_argument("--position-threshold-percent", type=float, default=POSITION_THRESHOLD_PERCENT,
                        help=f"most camera position error, in percent of the distance "
                             f"(default {POSITION_THRESHOLD_PERCENT})")
    parser.add_argument("--hollow-threshold-px", type=float, default=HOLLOW_THRESHOLD_PX,
                        help=f"extra RMS corner error a hollow board may have over the full one "
                             f"(default {HOLLOW_THRESHOLD_PX})")
    parser.add_argument("--csv", type=Path, metavar="PATH",
                        help="write every size tried, with its errors and failed limits")
    return parser.parse_args()


class Tester:
    """Evaluates boards at one pose. Caches per (square, share)."""

    def __init__(self, config, pose, thresholds, limits, hollow_threshold_px):
        """limits: rms px, rotation deg, position %."""
        self.config, self.pose, self.thresholds = config, pose, thresholds
        self.limits, self.hollow_threshold_px = dict(zip(LIMIT_NAMES, limits)), hollow_threshold_px
        # (square, share) -> evaluate result.
        self.results = {}

    def run(self, square_mm, share):
        key = (square_mm, share)
        if key not in self.results:
            self.results[key] = ev.evaluate(self.config, square_mm, share, self.pose, self.thresholds)
        return self.results[key]

    def failures(self, square_mm, share):
        """Failed limits. Empty = pass. Hollow needs full run first."""
        result = self.results[(square_mm, share)]
        if result["fail"]:
            return [result["fail"]]
        names = [name for name, limit in self.limits.items() if result[name] > limit]
        full = self.results.get((square_mm, None))
        if (share is not None and full is not None and not full["fail"]
                and result["rms"] > full["rms"] + self.hollow_threshold_px):
            names.append("hollow vs full")
        return names

    def passes(self, square_mm, share):
        # Full first, hollow compares to it.
        self.run(square_mm, None)
        if self.failures(square_mm, None):
            return False
        if share is not None:
            self.run(square_mm, share)
        return not self.failures(square_mm, share)


def write_csv(path, tester):
    """One row per board tried. Full, then hollow, by size."""
    columns = ["square_mm", "design", "frames", "skipped", "fewest_corners", "corners_used", "rms_px",
               "rms_over_full_px", "rotation_deg", "position_percent", "position_mm", "fails"]
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(columns)
        for square, share in sorted(tester.results, key=lambda k: (k[1] is not None, k[1] or 0, k[0])):
            r = tester.results[(square, share)]
            row = [square, "full" if share is None else f"hollow {share:.2f}",
                   r["frames"], r["skipped"], r["fewest"], r["used"]]
            if r["fail"]:
                row += [""] * 5
            else:
                full = tester.results.get((square, None))
                over = ("" if share is None or full is None or full["fail"]
                        else f"{r['rms'] - full['rms']:.4f}")
                row += [f"{r['rms']:.4f}", over, f"{r['rotation']:.4f}", f"{r['position']:.4f}",
                        f"{r['position_mm']:.1f}"]
            writer.writerow(row + [" + ".join(tester.failures(square, share))])


def estimated_square_mm(config, pose):
    """Start size, docs/charuco.md step 5."""
    cam_name, distance_m, yaw_deg, pitch_deg = pose
    bits = int(config["dictionary"].split("_")[1].split("X")[0]) + 2
    fx = ev.CAMERAS[cam_name]["f"]
    tilt = math.radians(ev.tilt_deg(yaw_deg, pitch_deg))
    marker_m = bits * BIT_PX * distance_m / (fx * math.cos(tilt))
    return marker_m / (config["marker_size_mm"] / config["square_size_mm"]) * 1000


def largest_fitting_square(config, pose, too_big_mm):
    """Largest whole mm square inside the image, below too_big_mm. Bisection."""
    lo, hi = 0, too_big_mm
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if ev.in_view(config, mid, pose):
            lo = mid
        else:
            hi = mid
    return lo


def smallest_square_mm(tester, share, start_mm, fits_mm):
    """Smallest whole mm square that passes. None if none up to the cap.
    Cap: 4x start, or largest that fits the image.
    - Grow 1.5x until a pass. Last try at cap.
    - First try passed: shrink 1.5x until a fail.
    - Bisect between fail and pass."""
    cap = min(int(4 * start_mm), fits_mm)
    if cap < 1:
        return None
    lo, hi = 0, min(int(math.ceil(start_mm)), cap)
    while not tester.passes(hi, share):
        if hi == cap:
            return None
        lo, hi = hi, min(int(math.ceil(hi * 1.5)), cap)
    while lo == 0 and hi > 1:
        smaller = int(hi / 1.5)
        if smaller < 1 or not tester.passes(smaller, share):
            lo = smaller
            break
        hi = smaller
    # lo fails or is 0, hi passes.
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if tester.passes(mid, share):
            hi = mid
        else:
            lo = mid
    return hi


def main():
    args = parse_args()
    shares = [float(s) for s in args.shares.split(",") if s.strip()]
    if any(not 0 < s < 0.5 for s in shares):
        raise ValueError("--shares must each be more than 0 and less than 0.5.")
    config = gen.load_board(args.config)
    thresholds = ev.load_thresholds(args.thresholds)
    print(f"{config['columns']}x{config['rows']} {config['dictionary']}, {ev.describe_pose(args.pose)}, "
          f"{ev.FRAMES} frames")

    limits = (args.rms_threshold_px, args.rotation_threshold_deg, args.position_threshold_percent)
    tester = Tester(config, args.pose, thresholds, limits, args.hollow_threshold_px)
    start = estimated_square_mm(config, args.pose)
    fits_mm = largest_fitting_square(config, args.pose, int(4 * start) + 1)
    results = []
    for share in [None] + shares:
        name = "full" if share is None else f"hollow {share:.2f}"
        square = smallest_square_mm(tester, share, start, fits_mm)
        if square is None:
            print(f"  {name:12} no size up to {min(int(4 * start), fits_mm)} mm square passes")
            if fits_mm < int(4 * start):
                print(f"  {'':12} largest square that fits in the image: {fits_mm} mm")
            continue
        _, rects, board_w, board_h = ev.board_parts(config, square, share)
        area = ev.black_area_mm2(rects)
        results.append((area, share, square, board_w, board_h))
        r = tester.results[(square, share)]
        print(f"  {name:12} square {square} mm, board {board_w:.0f} x {board_h:.0f} mm, "
              f"black {area:,.0f} mm^2")
        print(f"  {'':12} RMS {r['rms']:.3f} px, rotation {r['rotation']:.3f} deg, position "
              f"{r['position']:.2f} % of distance ({r['position_mm']:.0f} mm)")
    if args.csv:
        write_csv(args.csv, tester)
        print(f"Wrote {args.csv}")
    if not results:
        print("No board passes. Move the board closer, tilt it more, or raise the thresholds.")
        return 1

    area, share, square, board_w, board_h = min(results, key=lambda r: r[0])
    marker = square * config["marker_size_mm"] / config["square_size_mm"]
    hollow = "" if share is None else f" --hollow {share:.2f}"
    print(f"\nCheapest: {'full' if share is None else f'hollow {share:.2f}'}, square {square} mm, "
          f"board {board_w:.0f} x {board_h:.0f} mm, black {area:,.0f} mm^2")
    print(f"  set square_size_mm {square} and marker_size_mm {marker:g} in {args.config}, then:")
    print(f"  python3 tools/gen_charuco.py{hollow}")
    print(f"  python3 tools/eval_charuco.py --pose {ev.pose_text(args.pose)}{hollow}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError) as error:
        print(f"calc_cheapest_charuco failed: {error}", file=sys.stderr)
        sys.exit(1)
