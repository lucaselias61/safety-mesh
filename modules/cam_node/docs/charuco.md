# ChArUco board sizing

How large the board's markers and squares must be so every camera can read them.
The board file itself is described in [configuration](configuration.md#charuco-board).

One board defines the world frame for all cameras, so the camera that sees it
smallest sets the size.

## Inputs

| Camera | Color resolution (highest) | fx (px) |
|---|---|---|
| D455 | 1280x800 | ~643 |
| D435i | 1920x1080 | ~1363 |

- `fx`: focal length in pixels. `calibrate` prints it as `Color intrinsics ...`
  at start, `cam_node intrinsics` prints it with the distortion. Use the value
  for each camera.
- `Z`: camera to board distance. Here ~5 m for all cameras.
- `θ`: board tilt away from facing the camera. Here ~45°.
- `bit_px`: pixels per marker bit in the image. Here 3.4 px, see step 3.
- `N`: data bits per marker side, from the dictionary. `DICT_4X4_*` is 4,
  `DICT_5X5_*` is 5.

## Step 1: pixels from meters

A camera maps real size to image size by:

```text
size_px = fx × size_m / Z
```

- Twice the distance, half the pixels.
- Twice the fx, twice the pixels.

## Step 2: cells per marker

A marker is `N` data bits plus a 1-cell black border on each side:

```text
cells = N + 2
```

- `DICT_4X4`: 6 cells.
- `DICT_5X5`: 7 cells.

`marker_size_mm` is the full outer edge, border included. In meters here, `marker_m`, so one cell is:

```text
bit_m = marker_m / (N + 2)
```

## Step 3: pixels per bit

Steps 1 and 2 together:

```text
bit_px = fx × marker_m / ((N + 2) × Z)
```

How many pixels a bit needs:

- At least 2 px per bit for robust detection, from empirical testing in the
  Recursive ArUco paper [1].
- 20 x 20 px per marker as a rule of thumb, from the Kansas State thesis [2].
  For a `DICT_4X4` marker (6 cells) that is ~3.4 px per bit.

This guide uses 3.4 px per bit.

## Step 4: marker size from pixels per bit

Solve step 3 for the marker:

```text
marker_m = (N + 2) × bit_px × Z / fx
```

## Step 5: correct for tilt

A board tilted by `θ` looks shorter along the tilt axis by `cos θ`. Divide by
it:

```text
marker_m = (N + 2) × bit_px × Z / (fx × cos θ)
```

- 0°: × 1.00
- 30°: × 1.15
- 45°: × 1.41
- 60°: × 2.00

## Step 6: fill in the numbers

`bit_px` = 3.4, `Z` = 5 m, `θ` = 45° (`cos θ` = 0.707).

D455, `DICT_4X4`:

```text
marker = 6 × 3.4 × 5 / (643 × 0.707) = 102 / 454.6 = 0.224 m
```

All results:

| Camera | fx | `DICT_4X4` marker | `DICT_5X5` marker |
|---|---|---|---|
| D455 | 643 | 224 mm | 262 mm |
| D435i | 1363 | 106 mm | 124 mm |

The D455 sets the size: a `DICT_4X4` marker of at least ~225 mm.

## Step 7: check OpenCV's size filter

OpenCV drops marker candidates whose perimeter is under
`0.03 × max(width, height)`. Minimum side in pixels:

```text
min_side_px = 0.03 × max(width, height) / 4
```

- D455: 0.03 × 1280 / 4 = 9.6 px
- D435i: 0.03 × 1920 / 4 = 14.4 px

At 3.4 px per bit, a `DICT_4X4` marker is ~20 px on its shortest side, above
both.

## Step 8: square and board size

The square holds the marker with a white margin. Ratio `marker / square`
of 0.75 to 0.8 is usual:

```text
square_m = marker_m / 0.8
board_w  = columns × square_m
board_h  = rows × square_m
```

D455 `DICT_4X4` marker 0.224 m, so square 0.28 m:

| Squares | Inner corners | Board size |
|---|---|---|
| 3 x 3 | 4 | 0.84 x 0.84 m |
| 3 x 4 | 6 | 0.84 x 1.12 m |
| 4 x 5 | 12 | 1.12 x 1.40 m |
| 5 x 7 | 24 | 1.40 x 1.96 m |

- Inner corners are `(rows - 1) × (columns - 1)`. The pose needs at least 4.
- More corners give a steadier pose.

## Step 9: check the board fits the view

Visible area at distance `Z`:

```text
view_w = width × Z / fx
view_h = height × Z / fy
```

- D455 at 5 m: 9.95 x 6.23 m
- D435i at 5 m: 7.04 x 3.96 m

The whole board must be in view of every camera, with some margin.

## Trade-offs

Tilt changes the size the most. D455, `DICT_4X4`, 3.4 px per bit:

| Tilt | Marker | Square (0.8) |
|---|---|---|
| 0° | 159 mm | 198 mm |
| 30° | 183 mm | 229 mm |
| 45° | 224 mm | 280 mm |
| 60° | 317 mm | 397 mm |

- Less tilt: face the board toward the D455 if it is the hardest camera.
- `DICT_4X4` over `DICT_5X5`: fewer cells per marker, so bigger bits for the
  same print. `DICT_4X4_50` has enough IDs for boards up to 100 squares.
- 3.4 px per bit is near the detection limit. Light, glare and focus can push
  it either way, so size up if the board is not detected reliably.

## Check with the tools

The tools in `tools/` run on the host. `pick_charuco_pose.py` needs the camera
and a display, the others need only files.
Their shared code is the `tools/charuco/` package, the scripts are thin
command lines on top.

```sh
pip install "opencv-python>=4.7" pyrealsense2==2.58.*
```

1. Write the camera's intrinsics, see [usage](usage.md#print-the-color-intrinsics):

   ```sh
   cam_node intrinsics --serial <serial> > tools/fixtures/d455/intrinsics.json
   ```

2. Pick where the board will hang. Stop the cam-node container first, the
   camera opens only once:

   ```sh
   python3 tools/pick_charuco_pose.py --intrinsics tools/fixtures/d455/intrinsics.json \
       --out tools/fixtures/d455/charuco_pose.json
   ```

   - Click the board's center on the wall, panel or cardboard it will hang
     on. Depth around the click gives the plane, the board from `--board` is
     drawn on it.
   - `a`/`d` or the arrow keys turn the board by 5°, `[` and `]` by 1°.
     Click again to move it. Enter saves, Esc quits.
   - Saves the pose file and a PNG of the frame with the board drawn.

3. Find the cheapest board that passes at that pose. Each size stays centered
   on the picked spot. Tries full and hollow prints:

   ```sh
   python3 tools/calc_cheapest_charuco.py --pose tools/fixtures/d455/charuco_pose.json \
       --intrinsics tools/fixtures/d455/intrinsics.json
   ```

4. Put its sizes and `hollow` in `charuco.json`, then simulate `calibrate` and
   print:

   ```sh
   python3 tools/sim_calibration.py --pose tools/fixtures/d455/charuco_pose.json \
       --intrinsics tools/fixtures/d455/intrinsics.json
   python3 tools/gen_charuco.py
   ```

- The files in `tools/fixtures/d455/` are examples with serial `example`.
  Replace them with the real camera's.
- `sim_calibration.py` warns if the pose and the intrinsics come from
  different cameras.
- Pick again when the camera or the board's spot moves.
- Do it for the camera that sees the board smallest. Its pose sets the size.
- Images are ideal: even light, no glare, perfect print. Real errors are
  larger, so confirm on the real camera.

## Check on the real camera

Formulas assume a sharp, evenly lit, matte print. Confirm with any board:

1. Run `calibrate` and move the board toward the camera until
   `corners N/<total>` goes above 0.
2. Note that distance as `d`.
3. Needed marker ≈ current marker × `Z` / `d`, plus ~20% margin.

Measure the printed square and marker after printing, and put those values in
`charuco.json`. A wrong size scales the calibrated positions.

## Sources

1. Recursive ArUco Markers: A Scalable Fiducial Marker Design for Unmanned
   Aerial Vehicle Landing Pads. J. Sens. Actuator Netw.
   <https://doi.org/10.3390/jsan15050070>
2. R. J. Sleichter, Utilizing ArUco markers to define implement boundaries.
   Kansas State University.
   <https://krex.k-state.edu/server/api/core/bitstreams/458789df-fc7a-40a2-ba14-684140cfed65/content>
3. OpenCV `cv::aruco::DetectorParameters`, for `minMarkerPerimeterRate`.
   <https://docs.opencv.org/5.x/d1/dcd/structcv_1_1aruco_1_1DetectorParameters.html>
