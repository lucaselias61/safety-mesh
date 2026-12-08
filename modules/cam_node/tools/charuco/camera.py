"""Color camera model, from `cam_node intrinsics`.

- Continuous px: the top left pixel's corner is 0 0, its center 0.5 0.5.
- Distortion as calibrate hands it to OpenCV: k1 k2 p1 p2 k3.
"""

import json

import cv2
import numpy as np

# Models calibrate accepts.
SUPPORTED_MODELS = ("None", "Brown Conrady", "Modified Brown Conrady", "Inverse Brown Conrady")
# undistort stop. Far below corner error.
UNDISTORT_CRITERIA = (cv2.TERM_CRITERIA_COUNT | cv2.TERM_CRITERIA_EPS, 50, 1e-9)


def camera(w, h, fx, fy=None, cx=None, cy=None, dist=None):
    """Camera model. Continuous px.
    Defaults: fy = fx, principal point in the center, no distortion."""
    return dict(w=w, h=h, fx=fx, fy=fx if fy is None else fy,
                cx=w / 2 if cx is None else cx, cy=h / 2 if cy is None else cy,
                dist=np.zeros(5) if dist is None else np.array(dist, float))


def load_intrinsics(path):
    """`cam_node intrinsics` file -> camera, raw content (serial, format, fps)."""
    with path.open() as source:
        data = json.load(source)
    if data["model"] not in SUPPORTED_MODELS:
        raise ValueError(f"Distortion model {data['model']} in {path} is not supported by calibrate.")
    # SDK counts from pixel center, model from pixel corner.
    cam = camera(data["width"], data["height"], data["fx"], data["fy"],
                 data["ppx"] + 0.5, data["ppy"] + 0.5, data["coeffs"])
    return cam, data


def describe_camera(cam):
    """Camera -> readable line."""
    coeffs = " ".join(f"{c:.4g}" for c in cam["dist"])
    return (f"{cam['w']}x{cam['h']}, fx {cam['fx']:.1f}, fy {cam['fy']:.1f}, "
            f"principal point {cam['cx'] - 0.5:.1f} {cam['cy'] - 0.5:.1f}, distortion {coeffs}")


def camera_matrix(cam):
    """K, continuous px."""
    return np.array([[cam["fx"], 0, cam["cx"]], [0, cam["fy"], cam["cy"]], [0, 0, 1]])


def distort(cam, px):
    """Image px without distortion -> with distortion. Continuous px, shape (N, 2)."""
    if not cam["dist"].any():
        return px
    rays = np.column_stack([(px[:, 0] - cam["cx"]) / cam["fx"], (px[:, 1] - cam["cy"]) / cam["fy"],
                            np.ones(len(px))])
    out, _ = cv2.projectPoints(rays, np.zeros(3), np.zeros(3), camera_matrix(cam), cam["dist"])
    return out.reshape(-1, 2)


def undistort(cam, px):
    """Image px with distortion -> without. Continuous px, shape (..., 2). Inverse of distort."""
    if not cam["dist"].any():
        return px
    K = camera_matrix(cam)
    src = px.reshape(-1, 1, 2).astype(np.float64)
    # OpenCV 4: criteria only in undistortPointsIter. OpenCV 5: undistortPoints takes them.
    if hasattr(cv2, "undistortPointsIter"):
        out = cv2.undistortPointsIter(src, K, cam["dist"], np.eye(3), K, UNDISTORT_CRITERIA)
    else:
        out = cv2.undistortPoints(src, K, cam["dist"], R=np.eye(3), P=K, criteria=UNDISTORT_CRITERIA)
    return out.reshape(px.shape)


def rays(cam, px):
    """Image px with distortion -> rays, z = 1. Camera frame: x right, y down, z forward."""
    ideal = undistort(cam, px)
    return np.column_stack([(ideal[:, 0] - cam["cx"]) / cam["fx"], (ideal[:, 1] - cam["cy"]) / cam["fy"],
                            np.ones(len(ideal))])


def project_points(cam, points_m):
    """Camera frame points, m, shape (N, 3) -> image px with distortion. Continuous px."""
    ideal = np.column_stack([cam["fx"] * points_m[:, 0] / points_m[:, 2] + cam["cx"],
                             cam["fy"] * points_m[:, 1] / points_m[:, 2] + cam["cy"]])
    return distort(cam, ideal)
