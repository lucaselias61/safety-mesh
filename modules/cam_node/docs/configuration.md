# Configuration

`cam_node run` reads its camera and engine settings from env vars. Compose passes
them from `.env`. Start from [`.env.example`](../.env.example). Natively, load it
into the shell with `set -a; . ./.env; set +a`. Stream settings are in a
[file](#streams), not env vars.

All variables below are required unless stated otherwise. An empty value counts
as unset. A missing or invalid one stops `run` with its name.

## Config overwrites

| Variable | Meaning |
| --- | --- |
| `CAM_NODE_CONFIG_DIR` | Optional. Folder with the config files. Default `./config`. |
| `CAM_NODE_MODELS_DIR` | Optional. Folder with the models. Default `./models`. |

- Relative paths resolve from the working directory. Natively, run from `modules/cam_node`.
- Compose sets them to `/opt/cam_node/config` and `/opt/cam_node/models`, where it mounts the two folders. These win over `.env`.

## Camera

| Variable | Meaning |
| --- | --- |
| `CAM_NODE_CAMERA_SERIAL` | Camera serial. |

## Streams

[`streams.json`](../config/streams.json) sets the color and depth streams. One
file serves all cameras. Color and depth always both stream.

```json
{
  "color": {"format": "RGB8", "width": 640, "height": 480, "fps": 15},
  "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}
}
```

| Field | Meaning |
| --- | --- |
| `format` | SDK format name, such as `RGB8` or `Z16`. |
| `width`, `height` | Positive integers. Stream size in pixels. |
| `fps` | Positive integer. Stream rate. |

- `run` and the live test load it from `CAM_NODE_CONFIG_DIR/streams.json`.
- Every field is required. Unknown fields are rejected, they are usually typos.
- Detection needs color in `RGB8` or `BGR8`.
- Keep the depth fps equal to color's, or framesets miss a stream.
- Use profiles reported by the [streams command](usage.md#list-stream-profiles).

## Engine

The backend follows the build: TensorRT in a TensorRT build, else OpenCV DNN.

[`inference.json`](../config/inference.json) sets the model and detection settings.

```json
{
  "model_name": "yolo11n.onnx",
  "confidence_threshold": 0.25,
  "nms_threshold": 0.45,
  "input_size": 640,
  "precision": "fp32"
}
```

| Field | Meaning |
| --- | --- |
| `model_name` | Model file in `CAM_NODE_MODELS_DIR`. |
| `confidence_threshold` | Person score threshold, greater than 0 and at most 1. |
| `nms_threshold` | Overlap threshold for removing duplicate boxes, greater than 0 and at most 1. |
| `input_size` | Positive integer, square model input size. |
| `precision` | Optional: `fp32` (default), `fp16` or `int8`. Precision TensorRT computes in when it builds an engine from ONNX. `opencv_dnn` accepts only `fp32`. See [inference](inference.md#precision). |

- `run` loads it from `CAM_NODE_CONFIG_DIR/inference.json`.
- Unknown fields are rejected, they are usually typos.

See [inference](inference.md) for model and backend requirements.

## Manager

| Variable | Meaning |
| --- | --- |
| `MANAGER_HOST` | Optional. Manager host name or IP for the [telegram](outputs.md#telegram). Empty: no telegram. |
| `MANAGER_PORT` | Manager UDP port, 1 to 65535. Required with `MANAGER_HOST`. |

## Depth preset

[`presets/depth_high_accuracy_preset.json`](../config/presets/depth_high_accuracy_preset.json) sets the depth sensor's stereo matching. Same values as Intel's High Accuracy preset in librealsense 2.58.4.

- `run` loads it from `CAM_NODE_CONFIG_DIR/presets/depth_high_accuracy_preset.json` every time streaming starts. `calibrate` does not.
- Same layout as a RealSense Viewer export. To tune, export from the Viewer and replace the file.
- `//` and `/* */` comments are allowed.
- Missing keys keep the camera's current values.
- Needs advanced mode. If it is off, `run` turns it on and exits. The camera restarts and the next run loads the preset.
- The camera then reports its visual preset as Custom. This is expected.

## ChArUco board

[`calibration/charuco.json`](../config/calibration/charuco.json) describes the printed board used to find a camera's pose in the world frame. One file serves all cameras. All fields but `hollow` are required.

| Field | Meaning |
| --- | --- |
| `rows` | Squares along the board's Y axis, at least 2. |
| `columns` | Squares along the board's X axis, at least 2. |
| `square_size_mm` | Side of one square, in millimeters. |
| `marker_size_mm` | Side of one ArUco marker, in millimeters. Smaller than the square. |
| `dictionary` | ArUco dictionary, `DICT_<N>X<N>_<count>` with N from 4 to 7 and count 50, 100, 250 or 1000. |
| `hollow` | Optional. Print style: black squares keep only corner patches of this share of a square, more than 0 and less than 0.5. Leave it out for full squares. `calibrate` only checks the value, `tools/gen_charuco.py` and `tools/sim_calibration.py` use it. |

- The file must match the real board exactly. Accurately measure the squares.
- Generate the board with OpenCV 4.6 or newer. Older versions lay out boards with an even number of rows differently. An odd number of rows avoids the difference.
- The values in the repository are placeholders until the real board is printed.

The board frame is the world frame: origin at the board's top-left corner, X along the columns, Y along the rows, Z into the board.

## Calibration thresholds

[`calibration/thresholds.json`](../config/calibration/thresholds.json) sets how strict the `calibrate` command is. It is separate from the board file, so one board works with any tuning. Every field is optional and keeps its built-in default when missing. Without `--thresholds`, all defaults apply. An unknown field is an error, so a typo does not silently keep a default.

| Field | Default | Meaning |
| --- | --- | --- |
| `min_corner_share_per_frame` | `0.75` | Share of the board's corners a frame must show to be used. In (0, 1]. |
| `min_frame_share_per_corner` | `0.9` | Share of the used frames a corner must be seen in to count. In (0, 1]. |
| `min_corners_share_to_solve` | `0.9` | Share of the board's corners that must count to solve the pose. In (0, 1]. |
| `max_corner_shift_px` | `1.0` | RMS pixels a frame's corners may be from their mean over earlier frames. More stops calibration, since the camera or board moved. Positive. |

The repository file holds the defaults.

## Logging

`LOG_LEVEL` sets the text log verbosity: `debug`, `info` (default), `warn`
or `error`. Messages below it are dropped. Detections are logged at `debug`,
missing frames at `warn` and errors at `error`; `debug` and `info` go to
stdout, `warn` and `error` to stderr. An invalid value prints a warning and
uses `info`. It applies to the `run` worker loop and viewer messages; other
commands' output is unaffected.

## Rerun (live debugging)

Optional, like the settings above set through env vars. Logging is off when `RERUN_HOST` is
unset; an invalid value prints a warning and leaves the camera running
without logging.

| Variable | Meaning |
| --- | --- |
| `RERUN_HOST` | Rerun server to stream to, e.g. `host.docker.internal` on the same host, `rerun` in the root compose (see `modules/rerun`). Host name or IP only. |
| `RERUN_PORT` | Optional. The server's gRPC port, default `9876`. |
| `CAM_NODE_RERUN_MAX_FPS` | Optional. Maximum rate of color and depth images, default `5`; `0` logs no images. Detections and timings are logged every frame. |

[`rerun.json`](../config/rerun.json) sets how things are drawn. Read only with
`RERUN_HOST` set. A missing or invalid file prints a warning and leaves the
camera running without logging.

```json
{
  "keypoint_3d_radius_m": 0.1,
  "limb_3d_radius_m": 0.05,
  "depth_color_range_m": 6.0
}
```

| Field | Meaning |
| --- | --- |
| `keypoint_3d_radius_m` | Radius of a 3D keypoint, meters. |
| `limb_3d_radius_m` | Radius of a 3D limb, meters. |
| `depth_color_range_m` | Far end of the depth colormap, meters. The D455's ideal range ends near 6 m. |

- All fields are required and positive. Unknown fields are rejected.

Everything is logged under `cams/<serial>/` on the `capture_time` and
`frame` timelines: `color` (image, detections, keypoints, skeleton), `depth`
(depth image placed relative to color, shown as a point cloud), `space` (3D
keypoints and skeleton in the color camera frame, when depth is enabled) and
`health` (`wait_ms`, `detect_ms`, `deproject_ms`, `log_ms`, `age_ms`, `fps`). `wait_ms`
is time blocked waiting for frames, `detect_ms` is inference, `deproject_ms` is
placing keypoints in 3D from depth, `log_ms` is output time of the previous
frame and `age_ms` is color capture to 3D keypoints ready. Global time is mandatory. cam_node turns
it on for every streaming sensor at start and stops if a sensor does not support
it, if frames do not arrive in global time, or if a later frame is in another
domain. Build with `-DCAM_NODE_RERUN=OFF` to leave
the Rerun SDK out entirely.
