#!/usr/bin/env python3
"""Simulates calibrate on synthetic images. Prints how far off the camera pose comes out.

    pip install "opencv-python>=4.7"
    python3 tools/eval_charuco.py --pose D455:5:30             # camera:distance m:yaw deg
    python3 tools/eval_charuco.py --pose D455:5:30:15          # + pitch 15 deg
    python3 tools/eval_charuco.py --pose D455:5:30 --hollow    # hollow print

- Board = config, like gen_charuco.py. --hollow as given to gen_charuco.py.
- Pose: board centered in the image, at the distance, turned by yaw (vertical axis), then
  pitch (horizontal axis). Pitch optional. Total tilt at most MAX_TILT_DEG.
- Images: pinhole camera, supersampled, blurred, noisy. Detected like calibrate.
- Calibrate copy (src/world_pose.cpp, --thresholds), FRAMES frames:
  - skip frames with too few corners
  - fail if corners jump
  - drop corners seen in too few frames
  - solvePnP IPPE + LM on the mean corners
- Reports only, judges nothing. calc_cheapest_charuco.py judges.
- Ideal images: no lens distortion, uneven light or print defects. Real errors are larger.
"""

import argparse
import json
import math
import sys
from pathlib import Path

import cv2
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_charuco as gen  # noqa: E402

DEFAULT_CONFIG = gen.DEFAULT_CONFIG
DEFAULT_THRESHOLDS = DEFAULT_CONFIG.parent / "thresholds.json"
# CalibrationThresholds defaults, include/config.hpp. For fields the file leaves out.
THRESHOLD_DEFAULTS = {"min_corner_share_per_frame": 0.75, "min_frame_share_per_corner": 0.9,
                      "min_corners_share_to_solve": 0.9, "max_corner_shift_px": 1.0}
# calibrate's default --frames.
FRAMES = 30
# Images tried to get FRAMES. calibrate tries 30 s, about 450 frames at 15 fps.
MAX_IMAGES = 3 * FRAMES

# ---- Image model ----
# Board drawn at this resolution, then seen by the camera.
RASTER_PX_PER_MM = 10
# cv2.remap max 32767 px a side. Bigger boards get a coarser raster.
RASTER_MAX_PX = 32000
# Samples per pixel side. Smooth edges.
SUPERSAMPLE = 4
# Gray of printed black and white paper.
BLACK, WHITE = 30, 220
# Lens blur and sensor noise.
BLUR_SIGMA_PX = 0.8
NOISE_SIGMA = 3.0
# Crop margin, px. Covers the blur, so the crop changes no pixel.
CROP_MARGIN_PX = math.ceil(4 * BLUR_SIGMA_PX) + 2

# Max board tilt from facing the camera, yaw and pitch together.
MAX_TILT_DEG = 75

# Top color resolution and focal length, px. docs/charuco.md.
CAMERAS = {
    "D455": dict(w=1280, h=800, f=643.0),
    "D435i": dict(w=1920, h=1080, f=1363.0),
}


def tilt_deg(yaw_deg, pitch_deg):
    """Angle between board normal and camera view axis."""
    return math.degrees(math.acos(math.cos(math.radians(yaw_deg)) * math.cos(math.radians(pitch_deg))))


def parse_pose(text):
    """CAMERA:DISTANCE:YAW[:PITCH] -> (camera, m, yaw deg, pitch deg). For argparse."""
    parts = text.split(":")
    if len(parts) not in (3, 4) or parts[0] not in CAMERAS:
        raise argparse.ArgumentTypeError(
            f"expected CAMERA:DISTANCE:YAW[:PITCH] with CAMERA one of {', '.join(sorted(CAMERAS))}")
    try:
        distance, yaw = float(parts[1]), float(parts[2])
        pitch = float(parts[3]) if len(parts) == 4 else 0.0
    except ValueError:
        raise argparse.ArgumentTypeError("distance, yaw and pitch must be numbers") from None
    if distance <= 0:
        raise argparse.ArgumentTypeError("distance must be positive")
    if tilt_deg(yaw, pitch) > MAX_TILT_DEG:
        raise argparse.ArgumentTypeError(f"yaw and pitch together must tilt the board at most "
                                         f"{MAX_TILT_DEG} deg")
    return parts[0], distance, yaw, pitch


def pose_text(pose):
    """Pose -> --pose text."""
    cam_name, distance_m, yaw_deg, pitch_deg = pose
    text = f"{cam_name}:{distance_m:g}:{yaw_deg:g}"
    return text if pitch_deg == 0 else f"{text}:{pitch_deg:g}"


def describe_pose(pose):
    """Pose -> readable line."""
    cam_name, distance_m, yaw_deg, pitch_deg = pose
    return (f"{cam_name} at {distance_m:g} m, yaw {yaw_deg:g} deg, pitch {pitch_deg:g} deg, "
            f"tilt {tilt_deg(yaw_deg, pitch_deg):.1f} deg")


POSE_HELP = (f"camera ({', '.join(sorted(CAMERAS))}), board distance in meters, yaw (about the "
             f"vertical axis) and optional pitch (about the horizontal axis) in degrees, "
             f"for example D455:4.2:20 or D455:4.2:20:10")


def load_thresholds(path):
    """calibrate's thresholds. Missing fields get defaults."""
    with path.open() as source:
        thresholds = {**THRESHOLD_DEFAULTS, **json.load(source)}
    unknown = set(thresholds) - set(THRESHOLD_DEFAULTS)
    if unknown:
        raise ValueError(f"Unknown thresholds {', '.join(sorted(unknown))} in {path}.")
    return thresholds


# ---- Board ----

def board_parts(config, square_mm, share):
    """OpenCV board, black rects, board w and h. mm. Marker keeps the config's ratio."""
    marker_mm = square_mm * config["marker_size_mm"] / config["square_size_mm"]
    board, dictionary = gen.make_board(config, square_mm, marker_mm)
    rects = gen.black_rects(config, square_mm, board, dictionary, share)
    return board, rects, config["columns"] * square_mm, config["rows"] * square_mm


def black_area_mm2(rects):
    """Inked area, mm^2."""
    return sum(w * h for _, _, w, h in rects)


def raster_px_per_mm(board_w, board_h):
    """RASTER_PX_PER_MM, lower for huge boards. Still far finer than a camera pixel."""
    return min(RASTER_PX_PER_MM, RASTER_MAX_PX / max(board_w, board_h))


def raster(rects, board_w, board_h):
    """Board image: white, black rects."""
    k = raster_px_per_mm(board_w, board_h)
    image = np.full((int(round(board_h * k)), int(round(board_w * k))), WHITE, np.uint8)
    for x, y, w, h in rects:
        x0, y0 = int(round(x * k)), int(round(y * k))
        x1, y1 = int(round((x + w) * k)), int(round((y + h) * k))
        image[y0:y1, x0:x1] = BLACK
    return image


# ---- Camera ----

def homography(cam, board_w, board_h, distance_m, yaw_deg, pitch_deg):
    """Board mm (origin top left) -> image px, continuous. Board centered, yaw then pitch."""
    K = np.array([[cam["f"], 0, cam["w"] / 2], [0, cam["f"], cam["h"] / 2], [0, 0, 1]])
    y, p = math.radians(yaw_deg), math.radians(pitch_deg)
    yaw = np.array([[math.cos(y), 0, math.sin(y)], [0, 1, 0], [-math.sin(y), 0, math.cos(y)]])
    pitch = np.array([[1, 0, 0], [0, math.cos(p), -math.sin(p)], [0, math.sin(p), math.cos(p)]])
    R = yaw @ pitch
    center = np.array([board_w / 2, board_h / 2]) / 1000
    T = np.array([0, 0, distance_m]) - R[:, :2] @ center
    H = K @ np.column_stack([R[:, 0] / 1000, R[:, 1] / 1000, T])
    return K, R, T, H


def project(H, points_mm):
    """Board mm -> image px."""
    p = np.column_stack([points_mm, np.ones(len(points_mm))]) @ H.T
    return p[:, :2] / p[:, 2:]


def in_view(config, square_mm, pose):
    """Whole board inside the image?"""
    cam_name, distance_m, yaw_deg, pitch_deg = pose
    cam = CAMERAS[cam_name]
    board_w, board_h = config["columns"] * square_mm, config["rows"] * square_mm
    _, _, _, H = homography(cam, board_w, board_h, distance_m, yaw_deg, pitch_deg)
    outline = project(H, np.array([[0, 0], [board_w, 0], [board_w, board_h], [0, board_h]]))
    return bool(np.all((outline >= 0) & (outline <= [cam["w"], cam["h"]])))


def render_clean(board_raster, H, cam, board_w, board_h):
    """Board image, no noise. Draws only the board's crop, rest white. Same pixels as a full draw."""
    image = np.full((cam["h"], cam["w"]), WHITE, np.float32)
    outline = project(H, np.array([[0, 0], [board_w, 0], [board_w, board_h], [0, board_h]]))
    x0 = max(int(math.floor(outline[:, 0].min())) - CROP_MARGIN_PX, 0)
    y0 = max(int(math.floor(outline[:, 1].min())) - CROP_MARGIN_PX, 0)
    x1 = min(int(math.ceil(outline[:, 0].max())) + CROP_MARGIN_PX, cam["w"])
    y1 = min(int(math.ceil(outline[:, 1].max())) + CROP_MARGIN_PX, cam["h"])
    if x1 > x0 and y1 > y0:
        s = SUPERSAMPLE
        us, vs = np.meshgrid(x0 + (np.arange((x1 - x0) * s) + 0.5) / s,
                             y0 + (np.arange((y1 - y0) * s) + 0.5) / s)
        pts = np.stack([us, vs, np.ones_like(us)], -1) @ np.linalg.inv(H).T
        k = raster_px_per_mm(board_w, board_h)
        bx = pts[..., 0] / pts[..., 2] * k - 0.5
        by = pts[..., 1] / pts[..., 2] * k - 0.5
        hi = cv2.remap(board_raster, bx.astype(np.float32), by.astype(np.float32), cv2.INTER_NEAREST,
                       borderMode=cv2.BORDER_CONSTANT, borderValue=WHITE)
        image[y0:y1, x0:x1] = cv2.resize(hi.astype(np.float32), (x1 - x0, y1 - y0),
                                         interpolation=cv2.INTER_AREA)
    return cv2.GaussianBlur(image, (0, 0), BLUR_SIGMA_PX)


# ---- Calibration ----

def camera_pose_error(object_m, mean_px, K, R_true, T_true):
    """Solves the pose like calibrate. Returns rotation error deg, camera position error mm.
    mean_px in continuous coords."""
    ok, rvec, tvec = cv2.solvePnP(object_m, mean_px, K, None, flags=cv2.SOLVEPNP_IPPE)
    if not ok:
        return math.inf, math.inf
    rvec, tvec = cv2.solvePnPRefineLM(object_m, mean_px, K, None, rvec, tvec)
    R_est, _ = cv2.Rodrigues(rvec)
    rotation_deg = math.degrees(np.linalg.norm(cv2.Rodrigues(R_est.T @ R_true)[0]))
    # Camera position in board frame, as calibrate writes it.
    position_mm = np.linalg.norm(-R_est.T @ tvec.ravel() + R_true.T @ T_true) * 1000
    return rotation_deg, float(position_mm)


def calibrate(detect, total, thresholds):
    """Copy of world_pose::Estimator. detect() gives (corners, ids) or (None, None).
    Returns used ids, mean_px, detected (ids, px) per frame, frames, skipped, fewest corners
    in an image, fail reason or None."""
    sums, counts = np.zeros((total, 2)), np.zeros(total, int)
    out = {"used": None, "mean_px": None, "detected": [], "frames": 0, "skipped": 0,
           "fewest": total, "fail": None}
    for _ in range(MAX_IMAGES):
        if out["frames"] == FRAMES:
            break
        corners, ids = detect()
        found = 0 if ids is None else len(ids)
        out["fewest"] = min(out["fewest"], found)
        # Estimator::add. Too few corners: skip.
        if found < thresholds["min_corner_share_per_frame"] * total:
            out["skipped"] += 1
            continue
        # Corners jumped from their mean: board or camera moved.
        seen = counts[ids] > 0
        if seen.any():
            delta = corners[seen] - sums[ids[seen]] / counts[ids[seen], None]
            if np.sqrt(np.mean(np.sum(delta ** 2, axis=1))) > thresholds["max_corner_shift_px"]:
                out["fail"] = "corner shift"
                return out
        sums[ids] += corners
        counts[ids] += 1
        out["frames"] += 1
        out["detected"].append((ids, corners))
    if out["frames"] < FRAMES:
        out["fail"] = "too few frames"
        return out
    # Estimator::solve.
    used = np.flatnonzero((counts > 0) & (counts >= thresholds["min_frame_share_per_corner"] * out["frames"]))
    if len(used) < max(4, thresholds["min_corners_share_to_solve"] * total):
        out["fail"] = "too few corners"
        return out
    out.update(used=used, mean_px=sums[used] / counts[used, None])
    return out


def evaluate(config, square_mm, share, pose, thresholds):
    """Calibrates one board at the pose.
    Returns fail, corners, frames, skipped, fewest, used. If ok also rms and worst_px corner
    error, rotation deg, position % of distance and mm."""
    board, rects, board_w, board_h = board_parts(config, square_mm, share)
    truth_mm = board.getChessboardCorners()[:, :2]
    total = len(truth_mm)
    result = {"fail": None, "corners": total, "frames": 0, "skipped": 0, "fewest": 0, "used": 0}
    if not in_view(config, square_mm, pose):
        result["fail"] = "out of view"
        return result
    cam_name, distance_m, yaw_deg, pitch_deg = pose
    cam = CAMERAS[cam_name]
    K, R_true, T_true, H = homography(cam, board_w, board_h, distance_m, yaw_deg, pitch_deg)
    truth_px = project(H, truth_mm) - 0.5  # Continuous -> pixel center.
    params = cv2.aruco.CharucoParameters()
    params.cameraMatrix, params.distCoeffs = K, np.zeros(5)
    detector = cv2.aruco.CharucoDetector(board, params)

    clean = render_clean(raster(rects, board_w, board_h), H, cam, board_w, board_h)
    rng = np.random.default_rng(1)  # Same noise every board, fair compare.

    def detect():
        image = np.clip(clean + rng.normal(0, NOISE_SIGMA, clean.shape), 0, 255).astype(np.uint8)
        corners, ids, _, _ = detector.detectBoard(image)
        if ids is None:
            return None, None
        return corners.reshape(-1, 2).astype(np.float64), ids.flatten()

    run = calibrate(detect, total, thresholds)
    result.update(fail=run["fail"], frames=run["frames"], skipped=run["skipped"], fewest=run["fewest"],
                  used=0 if run["used"] is None else len(run["used"]))
    if run["fail"]:
        return result
    errors = np.concatenate([np.linalg.norm(px - truth_px[ids], axis=1) for ids, px in run["detected"]])
    object_m = np.column_stack([truth_mm[run["used"]], np.zeros(len(run["used"]))]) / 1000
    # Pixel center -> continuous, like K.
    rotation_deg, position_mm = camera_pose_error(object_m, run["mean_px"] + 0.5, K, R_true, T_true)
    result.update(rms=float(np.sqrt(np.mean(errors ** 2))), worst_px=float(errors.max()),
                  rotation=rotation_deg, position=position_mm / (distance_m * 1000) * 100,
                  position_mm=position_mm)
    return result


# ---- Command line ----

def parse_args():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--pose", type=parse_pose, required=True, metavar="CAMERA:DISTANCE:YAW[:PITCH]",
                        help=POSE_HELP)
    parser.add_argument("--config", type=Path, default=DEFAULT_CONFIG,
                        help="board config (default config/calibration/charuco.json)")
    parser.add_argument("--hollow", type=float, nargs="?", const=gen.DEFAULT_HOLLOW, metavar="SHARE",
                        help=f"board printed with gen_charuco.py --hollow (default {gen.DEFAULT_HOLLOW})")
    parser.add_argument("--thresholds", type=Path, default=DEFAULT_THRESHOLDS,
                        help="calibrate's thresholds (default config/calibration/thresholds.json)")
    return parser.parse_args()


def main():
    args = parse_args()
    if args.hollow is not None and not 0 < args.hollow < 0.5:
        raise ValueError("--hollow must be more than 0 and less than 0.5.")
    config = gen.load_board(args.config)
    thresholds = load_thresholds(args.thresholds)
    square = config["square_size_mm"]
    _, rects, board_w, board_h = board_parts(config, square, args.hollow)
    r = evaluate(config, square, args.hollow, args.pose, thresholds)

    design = "full" if args.hollow is None else f"hollow {args.hollow:.2f}"
    print(f"{describe_pose(args.pose)}, OpenCV {cv2.__version__}")
    print(f"board          {config['columns']}x{config['rows']} {config['dictionary']}, square {square:g} mm, "
          f"{design}, {board_w:.0f} x {board_h:.0f} mm, black {black_area_mm2(rects):,.0f} mm^2")
    if r["fail"] == "out of view":
        print("calibrate      fails, the board does not fit in the image")
        return 1
    print(f"calibrate      {'fails, ' + r['fail'] if r['fail'] else 'ok'}")
    print(f"frames         {r['frames']} used of {FRAMES}, {r['skipped']} skipped")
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
        print(f"eval_charuco failed: {error}", file=sys.stderr)
        sys.exit(1)
