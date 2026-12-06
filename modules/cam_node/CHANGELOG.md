# Changelog
All notable changes to this project will be documented in this file. See [conventional commits](https://www.conventionalcommits.org/) for commit guidelines.

- - -
## cam_node-0.6.0 - 2026-12-06
#### Features
- (**cam_node**) Rerun drawing settings from config/rerun.json - (f5cff2a) - lucaselias61
- (**cam_node**) print color intrinsics at calibration start - (92502c3) - lucaselias61
- (**cam_node**) print corners seen per frame during calibration - (8ab4e30) - lucaselias61
- (**cam_node**) load high accuracy depth preset on stream start - (20d28af) - lucaselias61
- (**cam_node**) add calibration thresholds, move ChArUco files to config/charuco/ - (5742611) - lucaselias61
- (**cam_node**) separate color and depth stream size and rate - (9d123f0) - lucaselias61
- (**comm**) add DetectionTelegram sender and receiver, send from cam_node - (c70a5ca) - lucaselias61
- (**compose**) add third camera 141722074614 - (df95ecf) - lucaselias61
- (**rerun**) add a shared RerunColors palette for cam_node and manager - (a448b1b) - lucaselias61
#### Documentation
- (**cam_node**) add ChArUco board sizing guide - (f7ffac3) - lucaselias61
#### Build system
- (**cam_node**) run clang-tidy in the Docker test stage - (c72df47) - lucaselias61
- (**cam_node**) tag images with cam_node version and rename build stages - (79d09f3) - lucaselias61
- use one core library per module and auto-detect tests - (2d009d7) - lucaselias61
#### Refactoring
- (**cam_node**) require CAM_NODE_CAMERA_SERIAL - (3e9ed80) - lucaselias61
- (**cam_node**) remove CAM_NODE_CAMERA_ENABLED and comment out optional env vars - (93df005) - lucaselias61
- (**cam_node**) prefix cam_node env vars - (a8367f7) - lucaselias61
- (**cam_node**) rename CALIBRATION_DIR to CALIBRATION_OUT_DIR - (e842c8a) - lucaselias61
- (**cam_node**) rename CONFIG_PATH and MODELS_PATH to CONFIG_DIR and MODELS_DIR - (cc1b5df) - lucaselias61
- (**cam_node**) move inference settings to a config file, split env files - (fa8a95a) - lucaselias61
- (**cam_node**) add config module, move streams and ChArUco settings to config files - (303dc19) - lucaselias61
- (**cam_node**) replace compose.calibrate.yaml with compose.tools.yaml - (99aa4ce) - lucaselias61
- (**cam_node**) log detections at debug level - (6f1d9cb) - lucaselias61
- (**rerun**) replace RERUN_URL with RERUN_HOST and RERUN_PORT - (e7fa709) - lucaselias61

- - -

## cam_node-0.5.0 - 2026-11-29
#### Features
- (**cam_node**) default extract_frames to 1280x720 - (f7aabd9) - lucaselias61
- (**cam_node**) add the resolution to extract_frames file names - (ddd3a59) - lucaselias61
- (**cam_node**) enlarge 3D keypoints and limbs in the Rerun viewer - (080b819) - lucaselias61
- (**cam_node**) add tool to save 1 fps PNGs - (f587827) - lucaselias61
- (**cam_node**) add tool to generate ChArUco as a pdf - (31297a9) - lucaselias61
- (**cam_node**) record to a Rerun .rrd file by default in rec_stream - (4013c60) - lucaselias61
- (**cam_node**) add tool to record depth and color to a .bag - (a8393d2) - lucaselias61
- (**cam_node**) calibrate by serial, add a compose service and script for all cameras - (f598eb5) - lucaselias61
- (**cam_node**) add calibrate --out to save the camera pose as JSON - (e02b1cf) - lucaselias61
- (**cam_node**) draw COCO pose skeletons in 2D and 3D in Rerun - (5412722) - lucaselias61
- (**cam_node**) compute 3D keypoints in the worker and show them in Rerun - (656dadd) - lucaselias61
- (**cam_node**) use median depth of a 5x5 window for keypoints - (81fa9c9) - lucaselias61
- (**cam_node**) lift 2D detections to 3D keypoints - (3e0def2) - lucaselias61
- (**cam_node**) add PoseCamFrame and color_pixel_to_point to geometry - (e3441f4) - lucaselias61
- (**cam_node**) add script to download YOLO11 pose models - (0194a32) - lucaselias61
- (**cam_node**) stop calibration when the board corners move - (a11c162) - lucaselias61
- (**cam_node**) calibrate with only the highest resolution color stream - (0138497) - lucaselias61
- (**cam_node**) add calibrate command for ChArUco camera pose - (e5bbfdd) - lucaselias61
- (**cam_node**) add ChArUco world pose estimator with test - (b05c23b) - lucaselias61
- (**cam_node**) add log time and frame age, require global time from RS devices - (c06e5cd) - lucaselias61
#### Bug Fixes
- (**cam_node**) record to .db3 - (2841d4b) - lucaselias61
- (**cam_node**) skip busy RealSense devices during discovery - (a80e4b1) - lucaselias61
- (**cam_node**) use a fixed depth colormap range in Rerun - (9888299) - lucaselias61
- (**compose**) use local image names and always build - (6aac012) - lucaselias61
#### Tests
- (**cam_node**) split tests into unit and live, add cam_pipeline_test - (a50a964) - lucaselias61
- (**cam_node**) add docker test stage and scripts/test.sh - (94a4333) - lucaselias61
#### Build system
- (**cam_node**) reuse the existing image on compose up instead of always building. The image name is unique enough - (ab11a37) - lucaselias61
- (**cam_node**) cache docker build dir - (7412ac0) - lucaselias61
#### Refactoring
- (**cam_node**) rename LoopTimings to CamNodeTimings - (9c2f1d5) - lucaselias61
- (**cam_node**) always stream color and depth, require calibration - (d16dd99) - lucaselias61
- (**cam_node**) read camera and engine settings from env vars - (83a85fc) - lucaselias61
- (**cam_node**) move Rerun logging into rec_stream - (14b26ed) - lucaselias61
- (**cam_node**) rename Detection to Detection2D - (d45a3b1) - lucaselias61
- (**cam_node**) move Frames and frame timing into frames.hpp - (836b7a6) - lucaselias61
- (**cam_node**) split Dockerfile into cpu and gpu build targets - (5378c2d) - lucaselias61
- (**cam_node**) resolve abs and relative paths for the config file. Mount at fixed path. - (6d5d843) - lucaselias61
- cam-node container rename - (bfec3fc) - lucaselias61
- add root compose and pick cpu or gpu with INFERENCE - (853e4fe) - lucaselias61

- - -

## cam_node-0.4.0 - 2026-11-13
#### Features
- (**cam_node**) add TENSORRT and RERUN docker build args - (9895bc2) - lucaselias61
- (**cam_node**) add engine.precision (fp32, fp16, int8) for TensorRT builds - (c0f9c90) - lucaselias61
- (**cam_node**) support YOLO pose models with shared decoder - (4c0ced8) - lucaselias61
#### Bug Fixes
- (**cam_node**) correct utils 'Precision' import - (1a078d3) - lucaselias61
#### Performance Improvements
- (**cam_node**) use uint8_t for Precision and LogLevel enums - (3069a5f) - lucaselias61
#### Refactoring
- (**cam_node**) remove view command and OpenCV preview - (6d2c8a7) - lucaselias61

- - -

## cam_node-0.3.0 - 2026-11-12
#### Features
- (**cam_node**) add Logger with LOG_LEVEL and Rerun ViewerSink - (9392b66) - lucaselias61
- (**cam_node**) add geometry module with RealSense calibration - (f5e1ab6) - lucaselias61
- (**cam_node**) add Docker host installer and pin shared build deps - (8e99695) - lucaselias61
- (**cam_node**) build and cache TensorRT engines from ONNX on first run - (a5ed856) - lucaselias61
#### Refactoring
- (**cam_node**) extract load_config in docker entrypoint - (7098062) - lucaselias61
- (**cam_node**) build Docker engines with cam_node, not trtexec - (e633df4) - lucaselias61
- (**cam_node**) move TensorRT engine into engines/tensorrt/ - (a45933e) - lucaselias61

- - -

## cam_node-0.2.0 - 2026-11-05
#### Features
- (**cam_node**) add Docker Compose deployment with TensorRT - (2149c37) - lucaselias61
- (**cam_node**) allow installation on Ubuntu 24.04 and newer - (2b679d0) - lucaselias61
- (**cam_node**) add --version flag - (8545a2e) - lucaselias61
#### Bug Fixes
- (**cam_node**) replace undefined check_cuda with handle_cuda_error - (bb714ee) - lucaselias61
#### Documentation
- (**cam_node**) clarify dependency installation on newer Ubuntu releases - (e0b715e) - lucaselias61
#### Refactoring
- rename src to modules - (de678a5) - lucaselias61

- - -

## cam_node-0.1.0 - 2026-11-03
#### Features
- (**cam_node**) add TensorRT inference engine - (9efb0bc) - lucaselias61
- (**cam_node**) display live detections in camera preview - (c860583) - lucaselias61
- (**cam_node**) configurable OpenCV DNN detection engine - (b7d6abf) - lucaselias61
- (**cam_node**) engine interface for model loading and detecting - (b5370ea) - lucaselias61
- (**cam_node**) expose hardware reset for camera class - (710566f) - lucaselias61
- (**cam_node**) view cli - (e63f43f) - lucaselias61
- (**cam_node**) configure camera streams from JSON - (26a2659) - lucaselias61
- (**cam_node**) feature flag for listing supported x active stream profiles - (892a08a) - lucaselias61
- (**cam_node**) list of all supported stream profiles - (b9a9714) - lucaselias61
- (**cam_node**) add cam_.is_ready condition for pipeline to start - (37c0029) - lucaselias61
- (**cam_node**) add streams getter cli - (c4cbd46) - lucaselias61
- (**cam_node**) implement vision model along with placeholders for future inference - (8630fc2) - lucaselias61
- (**cam_node**) cam worker for the detection pipeline handling - (0d3e87b) - lucaselias61
- (**cam_node**) rs2 wrapper for managing and getting frames from an active camera pipeline - (5bd57c9) - lucaselias61
- (**cam_node**) add cli app using CLI11 - (642c6c2) - lucaselias61
- (**cam_node**) the cpp script for discovery - (7618f0f) - lucaselias61
- (**cam_node**) the scripts needed to discover all connected devices and build the binary - (feabd83) - lucaselias61
- (**cam_node**) add data structure to retrive and save cam's metadata - (b3e14e5) - lucaselias61
- (**cam_node**) add data structure to retrive and save cam's metadata - (e05e436) - lucaselias61
- (**cam_node**) discover RealSense cameras and save intrinsics - (b89cc2f) - lucaselias61
- (**deprojection**) add deprojection module for cam frame - (776cf55) - lucaselias61
- (**streams**) add resolution sorting - (b476ba2) - lucaselias61
#### Bug Fixes
- (**cam_node**) correct bounding box handling and address clang-tidy warnings - (12d3ce9) - lucaselias61
- (**cam_node**) allow SDK exc to throw from stream profile getters - (7982b07) - lucaselias61
- (**cam_node**) always list supported profiles in streams command - (fe97c86) - lucaselias61
- (**cam_node**) missing early exit - (4c06697) - lucaselias61
- (**cam_node**) dangling reference - (77f0b64) - lucaselias61
- (**cam_node**) handle frame timeouts with try_wait_for_frames - (13493fa) - lucaselias61
- (**cam_node**) missing import - (c45a0fa) - lucaselias61
- (**cam_node**) define missing constructor - (b60dfe0) - lucaselias61
- (**cam_node**) correct exec path - (e44060b) - lucaselias61
#### Performance Improvements
- (**cam_node**) reuse buffers for color and depth preview - (e2a8ba8) - lucaselias61
#### Documentation
- (**cam_node**) GPU support for TensorRT backend - (096dee3) - lucaselias61
- (**cam_node**) describe build and dependency scripts - (78f24c4) - lucaselias61
- (**cam_node**) reorganize cam_node documentation and explain current behavior - (4a0e3eb) - lucaselias61
- (**cam_node**) note MIG for GPU acceleration - (d8a5239) - lucaselias61
- (**cam_node**) TensorRT backend build and usage - (28b2758) - lucaselias61
- (**cam_node**) inference engine docs - (6af9fa4) - lucaselias61
- (**cam_node**) update inference and realsense docs - (8b8377e) - lucaselias61
- (**cam_node**) update readme - (b4f97d7) - lucaselias61
- (**cam_node**) build logic - (2308494) - lucaselias61
- add READMEs - (c90c732) - lucaselias61
#### Build system
- (**cam_node**) add TensorRT setup and engine generation scripts - (d8f4399) - lucaselias61
- drop conan completly, pin Ubuntu 24.04 apt dependencies - (bf3e1e1) - lucaselias61
#### Refactoring
- (**cam_node**) group streams options into a struct - (d6c9cfa) - lucaselias61
- (**cam_node**) one file per cli command - (afa5d50) - lucaselias61
- (**cam_node**) move CLI subcommand implementations into cli.cpp - (1fa0524) - lucaselias61
- (**cam_node**) delegate error handling to main - (0c6f218) - lucaselias61
- (**cam_node**) delegate error handling to main - (dd2e661) - lucaselias61
- (**cam_node**) removed conan for simplicity and adde bootstraping scripts - (c7ad35e) - lucaselias61
- (**cam_node**) termination handling (docker or cmd line) for clean exit cleanup - (551fd18) - lucaselias61
- (**cam_node**) increased responsability delegated to class Camera - (756ae77) - lucaselias61
- (**cam_node**) subcommand renaming - (62f3145) - lucaselias61
- (**cam_node**) add CLI subcommand specific config files - (04d77f2) - lucaselias61
- (**cam_node**) discovery is not a seperate executable but a CLI. responsabilities have been separated for all usecases - (1992343) - lucaselias61
- (**config**) example file rename - (060eccc) - lucaselias61
- monorepo style SemVer - (5d7a1b4) - lucaselias61
#### Miscellaneous Chores
- (**cam_node**) drop macOS support and rename installer - (4dbc1b9) - lucaselias61
- (**cam_node**) remove view from run pipeline - (302ca32) - lucaselias61
- (**cam_node**) add clang-tidy configuration - (b3a10ac) - lucaselias61
- (**cam_node**) decresed fps on view cli - (cefaa21) - lucaselias61
- (**cam_node**) heatmap display with view cli - (2e7881a) - lucaselias61
- (**cam_node**) implement stream list filtering and sorting - (e57d8c6) - lucaselias61
- (**cam_node**) filter profiles by var 'key' - (6a7f5fd) - lucaselias61
- (**cam_node**) enabled streams logging - (971d9c7) - lucaselias61
- (**cam_node**) streams list keyed by unique id - (ef90416) - lucaselias61
- (**cam_node**) rework the list structure - (1ce25c0) - lucaselias61
- (**cam_node**) rework the list structure - (fab07d9) - lucaselias61
- (**cam_node**) built artifacts are separated between bin/ and build/ - (f39e2de) - lucaselias61
- (**cam_node**) cmake list file contains the new discover exec logic - (78c846e) - lucaselias61
- (**cam_node**) add conan for package managment and build presets - (1362f64) - lucaselias61
- (**cam_node**) add conan lock file, cmake list, main script, update gitignore - (b60d5b6) - lucaselias61
#### Style
- (**cam_node**) formatting - (33d43b2) - lucaselias61
- (**cam_node**) applied 'clang-format' formating - (bdbe8f7) - lucaselias61

- - -

Changelog generated by [cocogitto](https://github.com/cocogitto/cocogitto).