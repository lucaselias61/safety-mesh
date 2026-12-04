# Rerun

Shared [Rerun](https://rerun.io) viewer for live debugging. `cam_node` and
`manager` containers stream images, detections, robot keypoints and latency
to it, and all of them appear on one timeline. Monitoring only: nothing on
the safety path depends on it.

This module holds both the viewer container (`compose.yaml`, `Dockerfile`)
and `rerun_logger`, the C++ library nodes use to connect to it
(`CMakeLists.txt`, `include/`, `src/`, `cmake/`).

## Viewer

```sh
docker network create safety-mesh   # once per host
docker compose up -d --build
```

- Web viewer: `http://<host>:9090`
- Nodes: `RERUN_HOST=host.docker.internal` from containers on this host
  (cam_node's default setup), `rerun` from containers on the `safety-mesh`
  network, the host's IP from other machines. `RERUN_PORT` is `9876` unless
  changed here
- Native viewer: `rerun --connect rerun+http://<host>:9876/proxy`

### Layout

`tools/blueprint.py` builds a tabbed layout: World (all cameras and robots,
placed by the manager), Color (image, detections,
keypoints, skeletons), Depth, 3D (depth point cloud, 3D keypoints and
skeletons) and Health (latency and fps), with one view per camera.
The container sends it on every start, for the cameras on this host listed in
`.env`:

```sh
CAMERA_SERIALS=233322245,233322246
```

Empty, the viewer picks its own layout. After changing the list, run
`docker compose up -d`, which restarts the viewer and drops its buffered data.
To keep the data, also send the layout by hand:

```sh
pip install rerun-sdk==0.43.1   # same as RERUN_VERSION
python3 tools/blueprint.py <serial> [<serial> ...] --url rerun+http://<host>:9876/proxy
python3 tools/blueprint.py <serial> [<serial> ...] --out layout.rbl   # for `rerun layout.rbl`
```

`--url` makes it the default layout of the `safety_mesh` app on the running
viewer, so viewers that connect later get it too. A layout sent by hand lasts
until the viewer restarts.

`RERUN_MEMORY_LIMIT_GB` (default `2`) caps the data buffered for late viewers;
the oldest data is dropped past it. Keep `RERUN_VERSION` in
`Dockerfile` equal to `RERUN_SDK_VERSION` in `cmake/Rerun.cmake`.

## Logger library

`rerun_logger::ViewerConnection` holds what every node shares: reading
`RERUN_HOST` and `RERUN_PORT`, connecting to the shared `safety_mesh`
recording, entity paths under a per-node root (e.g. `cams/<serial>`), the
`frame` and `capture_time` timelines and the image rate limit. Each node sets
its own image rate (cam_node: `CAM_NODE_RERUN_MAX_FPS`). It knows nothing
about cameras or robots; each node converts its own types to Rerun archetypes
(cam_node: `src/viewer_sink.cpp`).

```cmake
if(NOT TARGET rerun_logger)
    add_subdirectory(../rerun ${CMAKE_BINARY_DIR}/rerun_logger)
endif()
target_link_libraries(my_node PRIVATE rerun_logger)
```

The first configure downloads the Rerun C++ SDK and builds its Arrow
dependency, which takes a few minutes.
