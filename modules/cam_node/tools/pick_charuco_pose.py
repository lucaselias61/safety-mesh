#!/usr/bin/env python3
"""Picks where the ChArUco board will hang, on a live frame. Writes the pose file for
sim_calibration.py and calc_cheapest_charuco.py.

    pip install "opencv-python>=4.7" pyrealsense2==2.58.*
    cam_node intrinsics --serial <serial> > tools/fixtures/d455/intrinsics.json
    python3 tools/pick_charuco_pose.py --intrinsics tools/fixtures/d455/intrinsics.json \\
        --out tools/fixtures/d455/charuco_pose.json

- Runs on the host with a display. Stop the cam-node container first, camera opens only once.
- Color at the intrinsics file's profile (calibrate's), depth aligned to it.
- Click the board center. Depth around it gives the surface plane. Board from --board drawn
  flat on it, with its x axis.
- a/d or arrows: turn 5 deg. [ ]: turn 1 deg. Click: move. Enter: save. Esc: quit.
- Writes the pose file and <out>.png, the frame with the board drawn.
- Needs a surface where the board goes: wall, panel, cardboard. In free air depth hits what is behind.
"""

import argparse
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

import cv2
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from charuco import board as cb  # noqa: E402
from charuco import camera as cm  # noqa: E402
from charuco import pose as cp  # noqa: E402
from charuco import projection as proj  # noqa: E402

WINDOW = "pick_charuco_pose"
# Auto exposure settle time.
WARMUP_S = 2.0
# Depth frames, median taken. Less noise for the plane fit.
CAPTURE_FRAMES = 10
# Depth at the click: median of this square, px.
CLICK_PATCH_PX = 7
# Plane fit square half side, px. Half the board's short side, clamped.
MIN_FIT_HALF_PX, MAX_FIT_HALF_PX = 8, 300
# Plane fit needs this many points and this share of valid depth.
MIN_FIT_POINTS = 200
MIN_VALID_SHARE = 0.5
# Refit drops points off the first plane by more than this or 3x its RMS.
MIN_OUTLIER_M = 0.01
# Rotation steps, deg.
COARSE_STEP_DEG, FINE_STEP_DEG = 5.0, 1.0
# Warn above these intrinsics differences. File may be stale or from another unit.
MAX_FOCAL_DIFF_PX, MAX_COEFF_DIFF = 0.5, 1e-3
# waitKeyEx codes for left and right: GTK, Qt, macOS, Windows.
LEFT_KEYS = {65361, 16777234, 63234, 2424832}
RIGHT_KEYS = {65363, 16777236, 63235, 2555904}
ENTER_KEYS, ESC_KEY = {10, 13}, 27
# Overlay colors, BGR.
BOARD_COLOR, AXIS_COLOR, FIT_COLOR = (0, 220, 0), (0, 0, 255), (255, 200, 0)
TEXT_COLOR, ERROR_COLOR = (255, 255, 255), (0, 0, 255)


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--intrinsics", type=Path, required=True,
                        help="`cam_node intrinsics` output of the camera")
    parser.add_argument("--serial", help="camera serial (default the intrinsics file's)")
    parser.add_argument("--board", type=Path, default=cb.DEFAULT_CONFIG,
                        help="board config (default config/calibration/charuco.json)")
    parser.add_argument("--out", type=Path, required=True, help="pose file to write")
    return parser.parse_args()


# ---- Camera ----

def capture(serial, info):
    """Returns color BGR, median depth aligned to color (m, NaN = none), SDK color intrinsics."""
    import pyrealsense2 as rs

    formats = {"RGB8": rs.format.rgb8, "BGR8": rs.format.bgr8}
    if info["format"] not in formats:
        raise ValueError(f"Color format {info['format']} is not supported, use RGB8 or BGR8.")
    pipeline = rs.pipeline()
    config = rs.config()
    config.enable_device(serial)
    config.enable_stream(rs.stream.color, info["width"], info["height"], formats[info["format"]], info["fps"])
    # Depth at color fps, else the camera's default.
    config.enable_stream(rs.stream.depth, rs.format.z16, info["fps"])
    if not config.can_resolve(rs.pipeline_wrapper(pipeline)):
        config.disable_stream(rs.stream.depth)
        config.enable_stream(rs.stream.depth)
    profile = pipeline.start(config)
    try:
        scale = profile.get_device().first_depth_sensor().get_depth_scale()
        align = rs.align(rs.stream.color)
        end = time.monotonic() + WARMUP_S
        while time.monotonic() < end:
            pipeline.wait_for_frames()
        depths, color = [], None
        for _ in range(CAPTURE_FRAMES):
            frames = align.process(pipeline.wait_for_frames())
            color, depth = frames.get_color_frame(), frames.get_depth_frame()
            if not color or not depth:
                continue
            depths.append(np.asanyarray(depth.get_data()).astype(np.float64) * scale)
        if color is None or not depths:
            raise RuntimeError("No color and depth frames from the camera.")
        image = np.asanyarray(color.get_data()).copy()
        if info["format"] == "RGB8":
            image = cv2.cvtColor(image, cv2.COLOR_RGB2BGR)
        intrinsics = color.get_profile().as_video_stream_profile().get_intrinsics()
    finally:
        pipeline.stop()
    stack = np.stack(depths)
    stack[stack <= 0] = np.nan
    return image, np.nanmedian(stack, axis=0), intrinsics


def check_intrinsics(sdk, info):
    """Warns if the camera's intrinsics differ from the file's."""
    focal = max(abs(sdk.fx - info["fx"]), abs(sdk.fy - info["fy"]),
                abs(sdk.ppx - info["ppx"]), abs(sdk.ppy - info["ppy"]))
    coeffs = max(abs(a - b) for a, b in zip(sdk.coeffs, info["coeffs"]))
    if focal > MAX_FOCAL_DIFF_PX or coeffs > MAX_COEFF_DIFF:
        print(f"Warning: the camera's intrinsics differ from the file's, by up to {focal:.2f} px "
              f"and {coeffs:.4f} in the distortion. Write the file again with cam_node intrinsics.",
              file=sys.stderr)


# ---- Geometry ----

def fit_half_px(cam, depth_m, board_w, board_h):
    """Plane fit square half side, px: half the board's short side at this depth."""
    half = cam["fx"] * min(board_w, board_h) / 2000 / depth_m
    return int(np.clip(half, MIN_FIT_HALF_PX, MAX_FIT_HALF_PX))


def patch(depth, u, v, half):
    """Depth square around u, v, clipped to the image. Returns it and its top left pixel."""
    h, w = depth.shape
    x0, y0 = max(u - half, 0), max(v - half, 0)
    return depth[y0:min(v + half + 1, h), x0:min(u + half + 1, w)], (x0, y0)


def plane_from_points(points):
    """Least squares plane. Returns normal, centroid, RMS distance."""
    centroid = points.mean(axis=0)
    _, _, vt = np.linalg.svd(points - centroid, full_matrices=False)
    normal = vt[2]
    rms = float(np.sqrt(np.mean(((points - centroid) @ normal) ** 2)))
    return normal, centroid, rms


def fit_board_pose(cam, depth, click, board_w, board_h, roll_deg):
    """Board pose on the surface at the click (pixel u, v).
    - Plane: fit to depth around the click, square sized by the board.
    - Center: click ray meets the plane.
    Returns pose, fit info. ValueError says what to fix."""
    u, v = click
    center_patch, _ = patch(depth, u, v, CLICK_PATCH_PX // 2)
    if np.all(np.isnan(center_patch)):
        raise ValueError("No depth at the click. Pick a spot on a surface.")
    half = fit_half_px(cam, float(np.nanmedian(center_patch)), board_w, board_h)
    square, (x0, y0) = patch(depth, u, v, half)
    valid = ~np.isnan(square)
    if valid.sum() < MIN_FIT_POINTS or valid.mean() < MIN_VALID_SHARE:
        raise ValueError(f"Only {valid.mean():.0%} valid depth around the click. Pick a dull, flat surface.")
    ys, xs = np.nonzero(valid)
    # Pixel centers, continuous px.
    pixels = np.column_stack([xs + x0 + 0.5, ys + y0 + 0.5])
    points = cm.rays(cam, pixels) * square[valid][:, None]
    normal, centroid, rms = plane_from_points(points)
    keep = np.abs((points - centroid) @ normal) <= max(3 * rms, MIN_OUTLIER_M)
    if keep.sum() >= MIN_FIT_POINTS:
        normal, centroid, rms = plane_from_points(points[keep])
    ray = cm.rays(cam, np.array([[u + 0.5, v + 0.5]]))[0]
    if abs(normal @ ray) < 1e-6:
        raise ValueError("The surface is edge on to the camera.")
    center = ray * (normal @ centroid) / (normal @ ray)
    pose = cp.from_plane(center, normal, roll_deg)
    fit = {"points": int(keep.sum()), "rms_mm": round(rms * 1000, 1),
           "square_px": [int(x0), int(y0), int(square.shape[1]), int(square.shape[0])]}
    return pose, fit


# ---- Drawing ----

def board_lines_px(cam, pose, config):
    """Board outline and grid lines, with distortion. Pixel coords."""
    square = config["square_size_mm"]
    board_w, board_h = cb.size_mm(config, square)
    _, _, _, H = proj.homography(cam, pose, board_w, board_h)
    outline = proj.outline_px(cam, H, board_w, board_h)
    t = np.linspace(0, 1, proj.OUTLINE_POINTS_PER_EDGE)
    grid = [np.column_stack([c * square + 0 * t, t * board_h]) for c in range(1, config["columns"])]
    grid += [np.column_stack([t * board_w, r * square + 0 * t]) for r in range(1, config["rows"])]
    grid = [cm.distort(cam, proj.project(H, line)) - 0.5 for line in grid]
    return outline - 0.5, grid, proj.fits_image(cam, outline)


def draw(image, cam, pose, fit, config):
    """Frame with board, x axis and fit square. Returns it and in view."""
    out = image.copy()
    if pose is None:
        return out, False
    outline, grid, in_view = board_lines_px(cam, pose, config)
    x, y, w, h = fit["square_px"]
    cv2.rectangle(out, (x, y), (x + w, y + h), FIT_COLOR, 1)
    for line in grid:
        cv2.polylines(out, [np.round(line).astype(np.int32)], False, BOARD_COLOR, 1, cv2.LINE_AA)
    cv2.polylines(out, [np.round(outline).astype(np.int32)], True, BOARD_COLOR, 2, cv2.LINE_AA)
    # x axis from the center, half the board long.
    half = config["columns"] * config["square_size_mm"] / 2000
    ends = cm.project_points(cam, np.array([pose.center_m, pose.center_m + pose.rotation[:, 0] * half])) - 0.5
    a, b = np.round(ends).astype(int)
    cv2.arrowedLine(out, tuple(map(int, a)), tuple(map(int, b)), AXIS_COLOR, 2, cv2.LINE_AA, tipLength=0.08)
    return out, in_view


def put_lines(image, lines, color):
    """Text lines top left on a dark translucent box, readable on any frame."""
    if not lines:
        return
    font, scale, pad, step = cv2.FONT_HERSHEY_SIMPLEX, 0.55, 8, 22
    width = max(cv2.getTextSize(text, font, scale, 1)[0][0] for text in lines)
    x1, y1 = 10 + width + pad, 24 + step * (len(lines) - 1) + pad
    box = image[0:y1, 0:x1]
    box[:] = (box * 0.4).astype(image.dtype)
    for i, text in enumerate(lines):
        cv2.putText(image, text, (10, 24 + step * i), font, scale, color, 1, cv2.LINE_AA)


def status_lines(pose, fit, in_view):
    if pose is None:
        return ["Click where the board's center will be."]
    view = "in view" if in_view else "NOT fully in view"
    return [cp.describe_pose(pose),
            f"plane fit {fit['points']} points, RMS {fit['rms_mm']} mm, board {view}",
            "a/d or arrows: turn 5 deg   [ ]: 1 deg   click: move   Enter: save   Esc: quit"]


# ---- Main ----

def save(path, image, pose, fit, config, board_path):
    """Writes the pose file and the frame next to it."""
    frame = path.with_suffix(".png")
    frame.parent.mkdir(parents=True, exist_ok=True)
    cv2.imwrite(str(frame), image)
    cp.save_pose(path, pose, picked_at=datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
                 board=f"{board_path.name}: {config['columns']}x{config['rows']}, "
                       f"square {config['square_size_mm']:g} mm",
                 plane_fit={"points": fit["points"], "rms_mm": fit["rms_mm"]}, frame=frame.name)
    print(f"Wrote {path} and {frame}")


def main():
    args = parse_args()
    cam, info = cm.load_intrinsics(args.intrinsics)
    serial = args.serial or str(info["serial"])
    if serial != str(info["serial"]):
        raise ValueError(f"{args.intrinsics} is from camera {info['serial']}, not {serial}.")
    config = cb.load_board(args.board)
    board_w, board_h = cb.size_mm(config, config["square_size_mm"])

    print(f"Capturing from {serial} at {info['width']}x{info['height']} {info['format']} {info['fps']} fps...")
    image, depth, sdk = capture(serial, info)
    check_intrinsics(sdk, info)

    state = {"click": None, "roll": 0.0, "pose": None, "fit": None, "error": None}

    def update():
        if state["click"] is None:
            return
        try:
            state["pose"], state["fit"] = fit_board_pose(cam, depth, state["click"], board_w, board_h,
                                                         state["roll"])
            state["error"] = None
        except ValueError as error:
            state["error"] = str(error)

    def on_mouse(event, x, y, flags, param):
        if event == cv2.EVENT_LBUTTONDOWN:
            state["click"] = (x, y)
            update()

    cv2.namedWindow(WINDOW, cv2.WINDOW_NORMAL | cv2.WINDOW_KEEPRATIO)
    cv2.resizeWindow(WINDOW, info["width"], info["height"])
    cv2.setMouseCallback(WINDOW, on_mouse)
    while True:
        shown, in_view = draw(image, cam, state["pose"], state["fit"], config)
        put_lines(shown, status_lines(state["pose"], state["fit"], in_view), TEXT_COLOR)
        if state["error"]:
            put_lines(shown, [""] * 3 + [state["error"]], ERROR_COLOR)
        cv2.imshow(WINDOW, shown)
        key = cv2.waitKeyEx(30)
        if key == ESC_KEY or cv2.getWindowProperty(WINDOW, cv2.WND_PROP_VISIBLE) < 1:
            print("Quit without saving.")
            return 1
        step = {ord("a"): -COARSE_STEP_DEG, ord("d"): COARSE_STEP_DEG,
                ord("["): -FINE_STEP_DEG, ord("]"): FINE_STEP_DEG}.get(key)
        if key in LEFT_KEYS:
            step = -COARSE_STEP_DEG
        elif key in RIGHT_KEYS:
            step = COARSE_STEP_DEG
        if step is not None:
            state["roll"] = (state["roll"] + step + 180) % 360 - 180
            update()
        if key in ENTER_KEYS and state["pose"] is not None and not state["error"]:
            if not in_view:
                print("Warning: the board does not fully fit in the image. sim_calibration.py will "
                      "report out of view.", file=sys.stderr)
            state["pose"].serial = serial
            saved, _ = draw(image, cam, state["pose"], state["fit"], config)
            put_lines(saved, status_lines(state["pose"], state["fit"], in_view)[:2], TEXT_COLOR)
            save(args.out, saved, state["pose"], state["fit"], config, args.board)
            return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        print(f"pick_charuco_pose failed: {error}", file=sys.stderr)
        sys.exit(1)
    finally:
        cv2.destroyAllWindows()
