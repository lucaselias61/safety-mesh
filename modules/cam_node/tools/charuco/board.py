"""ChArUco board from config/calibration/charuco.json. Same board as src/world_pose.cpp. mm."""

import json
from pathlib import Path

import cv2

DEFAULT_CONFIG = Path(__file__).resolve().parents[2] / "config" / "calibration" / "charuco.json"


def load_board(path):
    """Board config. Same checks as calibrate, plus hollow."""
    with path.open() as source:
        config = json.load(source)
    if config["rows"] < 2 or config["columns"] < 2:
        raise ValueError("rows and columns must be at least 2.")
    if not 0 < config["marker_size_mm"] < config["square_size_mm"]:
        raise ValueError("marker_size_mm must be positive and smaller than square_size_mm.")
    # At 0.5 patches touch, square is whole again.
    if "hollow" in config and not 0 < config["hollow"] < 0.5:
        raise ValueError("hollow must be more than 0 and less than 0.5.")
    return config


def make_board(config, square, marker):
    """OpenCV board and dictionary, sizes in mm."""
    name = config["dictionary"]
    if not hasattr(cv2.aruco, name):
        raise ValueError(f"Unknown dictionary {name}.")
    dictionary = cv2.aruco.getPredefinedDictionary(getattr(cv2.aruco, name))
    board = cv2.aruco.CharucoBoard((config["columns"], config["rows"]), square, marker, dictionary)
    return board, dictionary


def square_rects(x, y, square, hollow):
    """Black square: whole, or 4 corner patches of hollow × square."""
    if hollow is None:
        return [(x, y, square, square)]
    patch = hollow * square
    far = square - patch
    return [(x + dx, y + dy, patch, patch) for dx in (0, far) for dy in (0, far)]


def black_rects(config, square, board, dictionary, hollow=None):
    """Black (x, y, w, h) rects, mm. Origin top left, y down."""
    rects = []
    # Marker squares white, others black.
    marker_cells = set()
    for corners in board.getObjPoints():
        x, y = corners[0][0], corners[0][1]
        marker_cells.add((int(x // square), int(y // square)))
    for row in range(config["rows"]):
        for col in range(config["columns"]):
            if (col, row) not in marker_cells:
                rects += square_rects(col * square, row * square, square, hollow)

    bits_per_side = dictionary.markerSize
    for marker_id, corners in zip(board.getIds().flatten(), board.getObjPoints()):
        x0, y0 = float(corners[0][0]), float(corners[0][1])
        side = float(corners[1][0]) - x0
        cell = side / (bits_per_side + 2)
        bits = cv2.aruco.Dictionary.getBitsFromByteList(
            dictionary.bytesList[marker_id:marker_id + 1], bits_per_side)
        # Black border bit around the data bits. Bit 1 = white.
        grid = [[0] * (bits_per_side + 2) for _ in range(bits_per_side + 2)]
        for r in range(bits_per_side):
            for c in range(bits_per_side):
                grid[r + 1][c + 1] = int(bits[r][c])
        for r, line in enumerate(grid):
            # Merge black runs per row. Fewer rects, smaller PDF.
            c = 0
            while c < len(line):
                if line[c]:
                    c += 1
                    continue
                start = c
                while c < len(line) and not line[c]:
                    c += 1
                rects.append((x0 + start * cell, y0 + r * cell, (c - start) * cell, cell))
    return rects


def size_mm(config, square_mm):
    """Board w and h at this square size."""
    return config["columns"] * square_mm, config["rows"] * square_mm


def board_parts(config, square_mm, share):
    """OpenCV board, black rects, board w and h. mm. Marker keeps the config's ratio."""
    marker_mm = square_mm * config["marker_size_mm"] / config["square_size_mm"]
    board, dictionary = make_board(config, square_mm, marker_mm)
    rects = black_rects(config, square_mm, board, dictionary, share)
    return (board, rects, *size_mm(config, square_mm))


def black_area_mm2(rects):
    """Inked area, mm^2."""
    return sum(w * h for _, _, w, h in rects)
