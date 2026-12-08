"""A board at a pose, seen by the camera. Board mm, image continuous px."""

import numpy as np

from . import board as cb
from . import camera as cm
from . import pose as cp

# Outline points per edge. Distortion bends edges.
OUTLINE_POINTS_PER_EDGE = 32


def homography(cam, pose, board_w, board_h):
    """Board mm (origin top left) -> image px, no distortion.
    Board centered on the pose. Returns K, R, T, H."""
    K = cm.camera_matrix(cam)
    R = pose.rotation
    T = cp.origin_m(pose, board_w, board_h)
    H = K @ np.column_stack([R[:, 0] / 1000, R[:, 1] / 1000, T])
    return K, R, T, H


def project(H, points_mm):
    """Board mm -> image px without distortion."""
    p = np.column_stack([points_mm, np.ones(len(points_mm))]) @ H.T
    return p[:, :2] / p[:, 2:]


def outline_px(cam, H, board_w, board_h):
    """Board edge in the image, with distortion."""
    t = np.linspace(0, 1, OUTLINE_POINTS_PER_EDGE, endpoint=False)
    edges = [np.column_stack([t * board_w, 0 * t]), np.column_stack([board_w + 0 * t, t * board_h]),
             np.column_stack([(1 - t) * board_w, board_h + 0 * t]), np.column_stack([0 * t, (1 - t) * board_h])]
    return cm.distort(cam, project(H, np.concatenate(edges)))


def fits_image(cam, outline):
    """Every outline point inside the image?"""
    return bool(np.all((outline >= 0) & (outline <= [cam["w"], cam["h"]])))


def in_view(config, square_mm, pose, cam):
    """Whole board inside the image?"""
    board_w, board_h = cb.size_mm(config, square_mm)
    _, _, _, H = homography(cam, pose, board_w, board_h)
    return fits_image(cam, outline_px(cam, H, board_w, board_h))
