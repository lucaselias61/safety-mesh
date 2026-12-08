"""Shared code of the ChArUco tools. The scripts in tools/ are thin command lines on top.

- board: board config, OpenCV board, black rects to print or draw.
- camera: color camera model and distortion, from `cam_node intrinsics`.
- pose: board pose files and their geometry.
- projection: a board at a pose, seen by the camera.
- sim: synthetic images and a copy of calibrate.
"""
