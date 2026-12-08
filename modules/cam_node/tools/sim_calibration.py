#!/usr/bin/env python3
"""Simulates calibrate on synthetic images. Prints how far off the camera pose comes out.

    pip install "opencv-python>=4.7"
    python3 tools/sim_calibration.py --pose tools/fixtures/d455/charuco_pose.json \\
        --intrinsics tools/fixtures/d455/intrinsics.json

- Pose: board center and rotation from pick_charuco_pose.py.
- Camera: intrinsics and distortion from `cam_node intrinsics`, the stream calibrate uses.
- Board: --board, as calibrate and gen_charuco.py read it. Its optional hollow too.
- Simulation: charuco/sim.py.
- Reports only, judges nothing. calc_cheapest_charuco.py judges.
"""

import argparse
import sys
from pathlib import Path

import cv2

sys.path.insert(0, str(Path(__file__).resolve().parent))
from charuco import board as cb  # noqa: E402
from charuco import camera as cm  # noqa: E402
from charuco import pose as cp  # noqa: E402
from charuco import sim  # noqa: E402


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sim.add_input_args(parser)
    args = parser.parse_args()
    pose, cam = sim.load_inputs(args.pose, args.intrinsics)
    config = cb.load_board(args.board)
    thresholds = sim.load_thresholds(args.thresholds)
    hollow = config.get("hollow")
    square = config["square_size_mm"]
    _, rects, board_w, board_h = cb.board_parts(config, square, hollow)
    r = sim.evaluate(config, square, hollow, pose, cam, thresholds)

    design = "full" if hollow is None else f"hollow {hollow:.2f}"
    print(f"pose           {cp.describe_pose(pose)}")
    print(f"camera         {cm.describe_camera(cam)}")
    print(f"board          {config['columns']}x{config['rows']} {config['dictionary']}, square {square:g} mm, "
          f"{design}, {board_w:.0f} x {board_h:.0f} mm, black {cb.black_area_mm2(rects):,.0f} mm^2")
    print(f"OpenCV         {cv2.__version__}")
    if r["fail"] == "out of view":
        print("calibrate      fails, the board does not fit in the image")
        return 1
    print(f"calibrate      {'fails, ' + r['fail'] if r['fail'] else 'ok'}")
    print(f"frames         {r['frames']} used of {sim.FRAMES}, {r['skipped']} skipped")
    print(f"detection      fewest corners in an image {r['fewest']} of {r['corners']}")
    print(f"corners used   {r['used']} of {r['corners']}")
    if r["fail"]:
        return 1
    print(f"corner error   RMS {r['rms']:.3f} px, worst {r['worst_px']:.3f} px")
    print(f"rotation error {r['rotation']:.3f} deg")
    print(f"position error {r['position']:.2f} % of distance, {r['position_mm']:.1f} mm")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError) as error:
        print(f"sim_calibration failed: {error}", file=sys.stderr)
        sys.exit(1)
