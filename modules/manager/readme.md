# Manager

Handles the central coordination and safety decision pipeline.

# Specifications

Written in C++ because the Manager needs reliable state handling, safe concurrency, strict message validation, and deterministic safety decisions without memory-safety risks.

# Behaviour

- **Camera's Signal Health Check** 
  Receives heartbeat messages from all Camera Nodes and checks their status, latency, FPS, and calibration validity.

- **Human Pose Collection**  
  Receives detected poses in world coordinates from all Camera Nodes.

- **Robot Pose Collection**  
  Receives robot pose, position, speed, and operating state from the robots interfaces (SDK) or PLC layer.

- **Global Perception**
  Builds one shared view from all Camera Nodes. It merges detections of the same person using world-frame pose and timestamp similarity, removes duplicates, tracks humans across cameras, and maintains the latest known human positions in the world frame.

- **Distance Calculation**  
  Calculates the distance between each detected human and the active robots safety bubbles.

- **Safety Decision**  
  Evaluates whether each robot is allowed to run, should enter warning state, or must stop.

- **State Publisher**  
  Publishes the final robot safety state to the PLC. The PLC remains responsible for enforcing the robot stop.

# Inputs
[[Camera Node#Outputs]]
## Outputs

- *Message: Robot 1*

		{
			  "robot_serial": "22344555",
			  "robot_id": "robot_1"
			  "timestamp": "2026-06-23T15:42:10.140Z",
			  "state": "RUN",
			  "nearest_person_id": "person_4",
			  "distance_to_person_m": 0.42,
			  "source_cameras": ["cam_1", "cam_2"],
			  "orchestrator_status": "OK",
			  "latency_ms": 20,
		}

- *Message: Robot 2*

		{
			  "robot_serial": "22344555",
			  "robot_id": "robot_2"
			  "timestamp": "2026-06-23T15:42:10.140Z",
			  "state": "STOP",
			  "nearest_person_id": "person_2",
			  "distance_to_person_m": 0.20,
			  "source_cameras": ["cam_3"],
			  "orchestrator_status": "OK",
			  "latency_ms": 20,
		}

# Run

```sh
./scripts/build.sh                 # RERUN=OFF builds without the viewer
set -a; . ./.env; set +a           # see .env.example
./bin/manager run
```

With Docker, from this folder or from the repo root with all other containers:

```sh
cp .env.example .env               
docker compose up -d --build       
# repo root: 
docker compose up -d --build manager
```

- The image is `safety-mesh-manager:<version>`. `config/` is mounted read-only,
  so new robot or camera files need only a restart.
- Cameras send to UDP `MANAGER_PORT` on this host. In the root compose they
  reach it as `MANAGER_HOST=manager`.
- The PLC sees the host's IP, so its static ADS route must point to the host.

Tests:

```sh
docker compose -f compose.test.yaml run --rm test-manager-unit  # unit tests, any host
docker compose -f compose.test.yaml run --rm lint-manager       # clang-tidy, any host
docker compose -f compose.test.yaml run --rm test-manager-live  # every robot's pose from its PLC
```

- `../../scripts/check.sh manager` runs the unit tests and clang-tidy, as CI does.

- The live test connects to each PLC, reads the pose, checks that it updates
  within 1 s and prints the TCP in the world frame.
- Natively: build with `-DMANAGER_LIVE_TESTS=ON`, then `ctest --test-dir <build> -L live`.
- `manager pose --id <robot>` shows one robot's PLC values on one updating
  line until Ctrl+C. In Docker:
  `docker compose -f compose.tools.yaml run --rm cli pose --id <robot>`.
  - `--world` shows the joints and TCP in the world frame instead, in meters.
    Needs the DH values. Compare with a measured point to check the DH values
    and `base_to_world`.

`run` loads the config, logs the camera poses once, then runs until Ctrl+C. Press
it twice to stop without waiting for a PLC.

- One thread per robot polls its PLC (`MANAGER_RATE_HZ`, default 50 per second). ADS errors
  warn once and retry every poll. A slow PLC does not delay the others.
- The main thread receives the cameras.

It receives cam_node telegrams on UDP `MANAGER_PORT` and moves
their keypoints to the world frame. `LOG_LEVEL=debug` prints each one.

- Dropped: bad datagrams, cameras not in `CAMERA_SERIALS`, and telegrams
  not newer than the camera's last one. Each problem warns once.

Every poll also logs the distance from each robot to the closest person, with
`LOG_LEVEL=debug`.

- Checks every robot link, from the base through the joints to the TCP.
- A robot without DH values stops the start.
- Robot and body thickness are not subtracted, so the real gap is smaller.
- If a position (robot or people) is not updated for `MANAGER_STALE_MS` (default 500
  ms), it is ignored.

`run` loads the config folder (`MANAGER_CONFIG_DIR`, default `config`):

- `robots/*.json`: one file per robot. Adding a robot is adding its file.
  - `id`, `model`, `plc` (`ip`, `net_id`, `port`, `symbol`) and `joints` (DH
    table).
  - `base_to_world` is the robot base pose in the world (board) frame, 4x4 as
    rows, meters.
  - Two files with the same `id` stop the start.
- `cameras/<serial>.json`: camera poses written by `cam_node calibrate --out`
  (or the calibrate service in cam_node's `compose.tools.yaml`). An invalid file stops the start.
  - Every camera in `CAMERA_SERIALS` needs one, or the manager does not start.
- A missing `robots` folder means no robots.
- `rerun.json`: sizes of the joints, links, TCP and closest-person line in
  Rerun, in meters. Read only with `RERUN_HOST` set. A missing or invalid file
  turns Rerun off with a warning.
- `MANAGER_AMS_NET_ID` is this machine's AMS Net ID. It must match the static
  route on the PLC.
- The PLC sends the TCP in millimeters and joints in degrees.
- Joint positions and distances need every DH value in the robot file. While
  any is `null`, `run` does not start. `pose` still shows the PLC values.

With `RERUN_HOST` set, the camera poses go to `cams/<serial>` in the shared
recording, so cam_node's images, point clouds and keypoints appear in the world
frame. Robots go to `robots/<id>`: `joints`, `links`, `tcp`, and
`closest_points`, a line to the closest person labeled with its length. The
viewer layout's World tab shows both.

Each poll also logs `robots/<id>/health`, in ms. The Health tab shows every
robot in one plot:

- `idle_ms`: sleep before the poll. Near 0 means the poll fills the whole
  period at `MANAGER_RATE_HZ`.
- `read_ms`: ADS read of the robot pose.
- `log_ms`: text and Rerun output of the previous poll.
- `period_ms`: start of the previous poll to this one, 20 ms at 50 Hz.
- `people_age_ms`: oldest camera capture used, to now. Missing without fresh
  cameras. Needs the camera and manager clocks in sync.
