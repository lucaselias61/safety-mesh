"""Simulates calibrate on synthetic images of a board at a pose.

- Images: rendered through the camera model, supersampled, blurred, noisy. Detected like calibrate.
- Calibrate copy (src/world_pose.cpp, thresholds), FRAMES frames:
  - skip frames with too few corners
  - fail if corners jump
  - drop corners seen in too few frames
  - solvePnP IPPE + LM on the mean corners
- Ideal images: no uneven light, background or print defects. Real errors are larger.
"""

import json
import math
import sys
from pathlib import Path

import cv2
import numpy as np

from . import board as cb
from . import camera as cm
from . import pose as cp
from . import projection as proj

DEFAULT_THRESHOLDS = cb.DEFAULT_CONFIG.parent / "thresholds.json"
# CalibrationThresholds defaults, include/config.hpp. Fill missing fields.
THRESHOLD_DEFAULTS = {"min_corner_share_per_frame": 0.75, "min_frame_share_per_corner": 0.9,
                      "min_corners_share_to_solve": 0.9, "max_corner_shift_px": 1.0}
# calibrate's default --frames.
FRAMES = 30
# Images tried to get FRAMES. calibrate tries 30 s, about 450 frames at 15 fps.
MAX_IMAGES = 3 * FRAMES

# ---- Image model ----
# Board raster resolution, before the camera sees it.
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


# ---- Inputs ----

def add_input_args(parser):
    """--pose, --intrinsics, --board, --thresholds. Shared by the simulating scripts."""
    parser.add_argument("--pose", type=Path, required=True,
                        help="board pose file from pick_charuco_pose.py")
    parser.add_argument("--intrinsics", type=Path, required=True,
                        help="`cam_node intrinsics` output of the same camera")
    parser.add_argument("--board", type=Path, default=cb.DEFAULT_CONFIG,
                        help="board config (default config/calibration/charuco.json)")
    parser.add_argument("--thresholds", type=Path, default=DEFAULT_THRESHOLDS,
                        help="calibrate's thresholds (default config/calibration/thresholds.json)")


def load_thresholds(path):
    """calibrate's thresholds. Missing fields get defaults."""
    with path.open() as source:
        thresholds = {**THRESHOLD_DEFAULTS, **json.load(source)}
    unknown = set(thresholds) - set(THRESHOLD_DEFAULTS)
    if unknown:
        raise ValueError(f"Unknown thresholds {', '.join(sorted(unknown))} in {path}.")
    return thresholds


def load_inputs(pose_path, intrinsics_path):
    """Pose and camera. Warns if they come from different cameras."""
    pose = cp.load_pose(pose_path)
    cam, data = cm.load_intrinsics(intrinsics_path)
    if pose.serial and pose.serial != str(data["serial"]):
        print(f"Warning: pose from camera {pose.serial}, intrinsics from {data['serial']}.",
              file=sys.stderr)
    return pose, cam


# ---- Images ----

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


def render_clean(board_raster, H, cam, board_w, board_h):
    """Board image, no noise. Draws only the board's crop, same pixels as a full draw."""
    image = np.full((cam["h"], cam["w"]), WHITE, np.float32)
    outline = proj.outline_px(cam, H, board_w, board_h)
    x0 = max(int(math.floor(outline[:, 0].min())) - CROP_MARGIN_PX, 0)
    y0 = max(int(math.floor(outline[:, 1].min())) - CROP_MARGIN_PX, 0)
    x1 = min(int(math.ceil(outline[:, 0].max())) + CROP_MARGIN_PX, cam["w"])
    y1 = min(int(math.ceil(outline[:, 1].max())) + CROP_MARGIN_PX, cam["h"])
    if x1 > x0 and y1 > y0:
        s = SUPERSAMPLE
        us, vs = np.meshgrid(x0 + (np.arange((x1 - x0) * s) + 0.5) / s,
                             y0 + (np.arange((y1 - y0) * s) + 0.5) / s)
        # Sample -> board spot: undistort, then inverse H.
        ideal = cm.undistort(cam, np.stack([us, vs], -1))
        pts = np.concatenate([ideal, np.ones_like(us)[..., None]], -1) @ np.linalg.inv(H).T
        k = raster_px_per_mm(board_w, board_h)
        bx = pts[..., 0] / pts[..., 2] * k - 0.5
        by = pts[..., 1] / pts[..., 2] * k - 0.5
        hi = cv2.remap(board_raster, bx.astype(np.float32), by.astype(np.float32), cv2.INTER_NEAREST,
                       borderMode=cv2.BORDER_CONSTANT, borderValue=WHITE)
        image[y0:y1, x0:x1] = cv2.resize(hi.astype(np.float32), (x1 - x0, y1 - y0),
                                         interpolation=cv2.INTER_AREA)
    return cv2.GaussianBlur(image, (0, 0), BLUR_SIGMA_PX)


# ---- Calibration ----

def camera_pose_error(object_m, mean_px, K, dist, R_true, T_true):
    """Solves the pose like calibrate. Returns rotation error deg, camera position error mm.
    mean_px in continuous coords."""
    ok, rvec, tvec = cv2.solvePnP(object_m, mean_px, K, dist, flags=cv2.SOLVEPNP_IPPE)
    if not ok:
        return math.inf, math.inf
    rvec, tvec = cv2.solvePnPRefineLM(object_m, mean_px, K, dist, rvec, tvec)
    R_est, _ = cv2.Rodrigues(rvec)
    rotation_deg = math.degrees(np.linalg.norm(cv2.Rodrigues(R_est.T @ R_true)[0]))
    # Camera position in board frame, as calibrate writes it.
    position_mm = np.linalg.norm(-R_est.T @ tvec.ravel() + R_true.T @ T_true) * 1000
    return rotation_deg, float(position_mm)


def calibrate(detect, total, thresholds):
    """Copy of world_pose::Estimator. detect() -> (corners, ids) or (None, None).
    Returns dict: used, mean_px, detected, frames, skipped, fewest, fail."""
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


def evaluate(config, square_mm, share, pose, cam, thresholds):
    """Calibrates one board at the pose.
    Returns dict: fail, corners, frames, skipped, fewest, used.
    If ok also rms, worst_px, rotation deg, position % and position_mm."""
    board, rects, board_w, board_h = cb.board_parts(config, square_mm, share)
    truth_mm = board.getChessboardCorners()[:, :2]
    total = len(truth_mm)
    result = {"fail": None, "corners": total, "frames": 0, "skipped": 0, "fewest": 0, "used": 0}
    if not proj.in_view(config, square_mm, pose, cam):
        result["fail"] = "out of view"
        return result
    K, R_true, T_true, H = proj.homography(cam, pose, board_w, board_h)
    truth_px = cm.distort(cam, proj.project(H, truth_mm)) - 0.5  # Continuous -> pixel center.
    params = cv2.aruco.CharucoParameters()
    params.cameraMatrix, params.distCoeffs = K, cam["dist"]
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
    rotation_deg, position_mm = camera_pose_error(object_m, run["mean_px"] + 0.5, K, cam["dist"], R_true, T_true)
    result.update(rms=float(np.sqrt(np.mean(errors ** 2))), worst_px=float(errors.max()),
                  rotation=rotation_deg, position=position_mm / (cp.distance_m(pose) * 1000) * 100,
                  position_mm=position_mm)
    return result
