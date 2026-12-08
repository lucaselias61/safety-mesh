# Usage

Run commands from `cam_node/`.

## List cameras

```sh
./bin/cam_node list
```

Reads device names and serial numbers without starting streams.

## List stream profiles

```sh
./bin/cam_node streams --serial 233322245
./bin/cam_node streams --serial 233322245 --filter color --sort fps
```

Filters: `all`, `color`, `depth`, `infrared`. Sort keys: `all`, `fps`, `width`, `height`, `resolution`. Sorting is within each stream ID.

## Run detection

`run` reads its settings from env vars and `config/`, see [configuration](configuration.md).
Set `model_name` in [`config/inference.json`](../config/inference.json) to a
model in `models/`. Copy [`.env.example`](../.env.example), set `CAM_NODE_CAMERA_SERIAL`,
then load it into the shell. Run from `modules/cam_node`, so `./config` and
`./models` resolve:

```sh
cp .env.example .env
set -a; . ./.env; set +a
./bin/cam_node run
```

`run` has no options. It does not start without `CAM_NODE_CAMERA_SERIAL`. Stop with Ctrl+C. SIGTERM also requests shutdown.

Missing cameras, invalid configuration and initialization failures return a nonzero exit code. See [outputs](outputs.md) for detection results.

## Calibrate the camera pose

Finds where the camera sits in the world frame from the ChArUco board in view.
The board file is described in [configuration](configuration.md#charuco-board).

```sh
./bin/cam_node calibrate --serial 233322245 --board config/calibration/charuco.json
./bin/cam_node calibrate --serial 233322245 --board config/calibration/charuco.json --frames 60 --timeout 60
./bin/cam_node calibrate --serial 233322245 --board config/calibration/charuco.json --out calibration/233322245.json
./bin/cam_node calibrate --serial 233322245 --board config/calibration/charuco.json --thresholds config/calibration/thresholds.json
```

- Streams only color, at the camera's highest resolution in RGB8 or BGR8, at
  the lowest fps for it. That allows the longest exposure, so less noise in dim
  light. Needs no camera config.
- `--frames` (default 30) is how many frames with enough of the board are
  averaged. Frames that show too little of the board are skipped.
- `--timeout` (default 30 s) stops with an error if not enough frames show the
  board in time.
- `--thresholds` reads the limits below from a file, see
  [configuration](configuration.md#calibration-thresholds). Without it, the
  built-in defaults apply.
- Keep the camera and board still while it runs. It stops with an error if a
  frame's board corners are more than `max_corner_shift_px` (default 1 px RMS)
  from their mean over the earlier frames.

It prints the result, for example:

```text
Camera 233322245 pose in the board frame
  estimated at   2026-11-18T03:12:45Z
  frames used    30
  corners used   24
  reprojection   0.185 px
  position (m)   x 0.2730  y 0.1610  z -0.5470
  camera_to_world (meters)
    [  0.97570  -0.10900   0.19020   0.27300]
    ...
```

`--out` also writes it as JSON, for the manager's camera extrinsics. Content,
shortened:

```json
{
  "serial": "233322245",
  "estimated_at": "2026-11-18T03:12:45Z",
  "frames": 30,
  "corners": 24,
  "reprojection_error_px": 0.185,
  "camera_to_world": [
    [0.9757, -0.109, 0.1902, 0.273],
    ...
  ]
}
```

- `camera_to_world` is 4x4, as rows, in meters. It maps a point in the color
  camera frame (x right, y down, z forward) to the board frame.
- An existing file is replaced.

`position` is the camera's position in the board frame. `camera_to_world` maps a
point in the color camera frame to the board frame. A reprojection error well
above 1 px usually means the board file does not match the printed board or the
board moved. The result is printed only, not saved.

In Docker, stop the service first, since a camera can be opened only once.
The `calibrate` service in `compose.tools.yaml` passes the board, thresholds
and output paths, see [Docker](docker.md#calibrate-camera-poses):

```sh
docker compose down
CAM_NODE_CAMERA_SERIAL=233322245 docker compose -f compose.tools.yaml run --rm calibrate
```

## Print the color intrinsics

```sh
./bin/cam_node intrinsics --serial 233322245
./bin/cam_node intrinsics --serial 233322245 > calibration/233322245_intrinsics.json
```

Prints the factory intrinsics and lens distortion of the color stream
`calibrate` uses, as JSON. Starts no stream. For example:

```json
{
  "serial": "233322245",
  "name": "Intel RealSense D455",
  "stream": "Color",
  "format": "RGB8",
  "fps": 5,
  "width": 1280,
  "height": 800,
  "fx": 640.8,
  "fy": 640.1,
  "ppx": 643.2,
  "ppy": 395.7,
  "model": "Inverse Brown Conrady",
  "coeffs": [-0.0551, 0.0652, -0.0006, 0.0009, -0.0209]
}
```

- `ppx` and `ppy` count from the center of the top left pixel, like OpenCV.
- `coeffs` are in SDK order. `calibrate` hands them to OpenCV as `k1 k2 p1 p2 k3`.
- `tools/sim_calibration.py --intrinsics <file>` simulates `calibrate` with
  these values, distortion included. See [ChArUco board](charuco.md#check-with-the-tools).

In Docker, `-T` turns off the TTY. With a TTY, stderr goes to the same stream
as stdout, so error and SDK messages would land in the file:

```sh
docker compose -f compose.tools.yaml run --rm -T cli intrinsics --serial 233322245 > 233322245_intrinsics.json
```

## Record depth and color

`tools/rec_stream.py` records the camera's depth and color streams to a
RealSense recording file. It runs on the host in a Python venv, not in the image.

```sh
python3 -m venv .venv && . .venv/bin/activate
pip install "pyrealsense2==2.58.*"   # match REALSENSE_VERSION in the Dockerfile
python3 tools/rec_stream.py --out recordings/
python3 tools/rec_stream.py --out recordings/ --duration 30
python3 tools/rec_stream.py --out take1.db3 --serial 233322245
```

- `--out` ending in `.db3` or `.bag` is the file path. Anything else is a
  directory and the file is named `<serial>_<UTC start>.db3`, e.g.
  `233322245_20261124T154210Z.db3`. An existing file is not overwritten.
- `.db3` is rosbag2. The PyPI wheels are built with rosbag2 and record only
  to `.db3`. `.bag` (rosbag1) is for SDK builds without rosbag2.
- `--streams` (default `modules/cam_node/config/streams.json`) gives the
  stream settings `run` uses.
- The camera is `--serial`, else `CAM_NODE_CAMERA_SERIAL` in `--env` (default
  `modules/cam_node/.env`), else the only connected camera.
- `--duration` (default 0) stops after that many seconds. 0 records until
  Ctrl+C. SIGTERM also stops it.
- The file keeps raw Z16 depth, color, timestamps, intrinsics and depth scale.
  Open it in `realsense-viewer`.
- Not compressed. The defaults write about 23 MB/s.

`pyrealsense2` on PyPI has no macOS build. Stop `cam_node` first, since a
camera can be opened only once.
