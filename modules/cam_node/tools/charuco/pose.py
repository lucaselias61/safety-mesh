"""Board pose files. pick_charuco_pose.py writes them, sim_calibration.py and
calc_cheapest_charuco.py read them.

- Camera frame: x right, y down, z forward, m. Same as calibrate.
- Board frame: origin top left corner, x along columns, y along rows, z into the board.
- Pose = board center, not corner. Any board size stays centered on the picked spot.
- board_rotation columns: board x, y, z axes in the camera frame.
- distance_m, tilt_deg, roll_deg: for reading only.
"""

import json
import math
import re
from dataclasses import dataclass

import numpy as np

# Max error vs a true rotation. Lets rounded file values pass.
ROTATION_TOLERANCE = 1e-3


@dataclass
class Pose:
    rotation: np.ndarray  # 3x3. Columns: board x, y, z axes in the camera frame.
    center_m: np.ndarray  # Board center in the camera frame.
    serial: str = ""


def level_x(z):
    """Board x at roll 0: in the board plane, square to camera y.
    Level camera sees the top edge level."""
    x = np.cross([0.0, 1.0, 0.0], z)
    if np.linalg.norm(x) < 1e-6:
        # Board faces up or down: no level direction, use camera x.
        x = np.array([1.0, 0.0, 0.0]) - z[0] * z
    return x / np.linalg.norm(x)


def from_plane(center_m, normal, roll_deg):
    """Board on a plane, centered on center_m.
    - normal: either sign, flipped to point away from the camera.
    - roll_deg: turn about the normal, from level_x toward board y."""
    center_m = np.asarray(center_m, float)
    z = np.asarray(normal, float) / np.linalg.norm(normal)
    if z @ center_m < 0:
        z = -z
    level = level_x(z)
    a = math.radians(roll_deg)
    x = math.cos(a) * level + math.sin(a) * np.cross(z, level)
    y = np.cross(z, x)
    return Pose(np.column_stack([x, y, z]), center_m)


def distance_m(pose):
    """Camera to board center."""
    return float(np.linalg.norm(pose.center_m))


def tilt_deg(pose):
    """Angle between board normal and camera-to-center line. 0 = facing the camera."""
    cos = pose.rotation[:, 2] @ pose.center_m / distance_m(pose)
    return math.degrees(math.acos(min(1.0, max(-1.0, cos))))


def roll_deg(pose):
    """Board x turn about its normal, from level_x."""
    x, z = pose.rotation[:, 0], pose.rotation[:, 2]
    level = level_x(z)
    return math.degrees(math.atan2(np.cross(level, x) @ z, level @ x))


def origin_m(pose, board_w_mm, board_h_mm):
    """Board top left corner in the camera frame, for this board size."""
    half = np.array([board_w_mm, board_h_mm]) / 2000
    return pose.center_m - pose.rotation[:, :2] @ half


def describe_pose(pose):
    """Pose -> readable line."""
    x, y, z = pose.center_m
    return (f"board center {distance_m(pose):.2f} m away (x {x:+.2f} y {y:+.2f} z {z:.2f} m), "
            f"tilt {tilt_deg(pose):.1f} deg, roll {roll_deg(pose):.1f} deg")


def check(pose, source):
    """ValueError if the pose is not a board in front of the camera."""
    R = pose.rotation
    if R.shape != (3, 3) or np.abs(R.T @ R - np.eye(3)).max() > ROTATION_TOLERANCE or np.linalg.det(R) < 0:
        raise ValueError(f"board_rotation in {source} is not a rotation.")
    if pose.center_m.shape != (3,) or pose.center_m[2] <= 0:
        raise ValueError(f"board_center_m in {source} must be in front of the camera, z > 0.")
    if R[:, 2] @ pose.center_m <= 0:
        raise ValueError(f"The board in {source} faces away from the camera.")


def load_pose(path):
    """Pose file -> Pose."""
    with path.open() as source:
        data = json.load(source)
    pose = Pose(np.array(data["board_rotation"], float), np.array(data["board_center_m"], float),
                str(data.get("serial", "")))
    check(pose, path)
    return pose


def save_pose(path, pose, **extra):
    """Writes pose and readable values. extra goes last."""
    content = {
        "serial": pose.serial,
        **{key: extra.pop(key) for key in ("picked_at",) if key in extra},
        "board_center_m": [round(float(v), 4) + 0.0 for v in pose.center_m],
        "board_rotation": [[round(float(v), 6) + 0.0 for v in row] for row in pose.rotation],
        "distance_m": round(distance_m(pose), 3),
        "tilt_deg": round(tilt_deg(pose), 1),
        "roll_deg": round(roll_deg(pose), 1),
        **extra,
    }
    # Number lists on one line. Rotation reads as 3 rows.
    text = re.sub(r"\[[^\[\]{}]*\]", lambda m: re.sub(r"\s+", " ", m.group()).replace("[ ", "[").replace(" ]", "]"),
                  json.dumps(content, indent=2))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text + "\n")
