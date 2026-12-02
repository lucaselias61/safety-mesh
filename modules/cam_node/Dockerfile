# Plain Ubuntu, no NVIDIA base image. compose.inference.yaml picks the final stage
# with build.target. BuildKit builds only the stages it needs.
# - build-base: compilers and RealSense from source. Shared by both backends.
# - build-cpu, build-gpu: cam_node with or without TensorRT.
# - test-base, test, test-runner: unit and live tests, clang-tidy. Not part of any image.
# - runtime-base: runtime libraries. Shared by both backends.
# - runtime-cpu, runtime-gpu: final images. runtime-gpu adds the CUDA and TensorRT runtime.
# - The GPU driver comes from the host through the NVIDIA Container Toolkit.

# CUDA and TensorRT from NVIDIA's APT repository. Keep the pair compatible.
# Declared here so build-gpu and runtime-gpu share one value.
ARG CUDA_VERSION=13.2
ARG TENSORRT_VERSION=10.16.1.11-1+cuda13.2
ARG CUDA_KEYRING_URL=https://developer.download.nvidia.com/compute/cuda/repos/ubuntu2404/x86_64/cuda-keyring_1.1-1_all.deb


FROM ubuntu:24.04 AS build-base

# Every RUN after an ARG sees it, so a changed value rebuilds those layers.
# Each ARG is declared just before the first step that needs it.
ENV DEBIAN_FRONTEND=noninteractive

# Build dependencies pinned in the file shared with the native installer.
COPY scripts/ubuntu-24.04-packages.txt /tmp/ubuntu-24.04-packages.txt
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        $(sed 's/#.*//' /tmp/ubuntu-24.04-packages.txt) \
        ca-certificates git pkg-config \
        libusb-1.0-0-dev libudev-dev libssl-dev \
    && rm -rf /var/lib/apt/lists/* /tmp/ubuntu-24.04-packages.txt

ARG REALSENSE_VERSION=2.58.4
# Parallel compile jobs. Each can use 1-2 GB RAM. Too many freeze small hosts.
ARG BUILD_JOBS=2

# Userspace USB backend: no RealSense kernel modules are installed on the host.
RUN git clone --depth 1 --branch "v${REALSENSE_VERSION}" \
        https://github.com/realsenseai/librealsense.git /tmp/librealsense \
    && cmake -S /tmp/librealsense -B /tmp/librealsense/build \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local \
        -DBUILD_SHARED_LIBS=ON -DFORCE_RSUSB_BACKEND=ON \
        -DBUILD_EXAMPLES=OFF -DBUILD_GRAPHICAL_EXAMPLES=OFF \
        -DBUILD_GLSL_EXTENSIONS=OFF -DBUILD_TOOLS=OFF \
        -DBUILD_PYTHON_BINDINGS=OFF -DBUILD_WITH_DDS=OFF \
        -DBUILD_ROSBAG2=OFF -DCHECK_FOR_UPDATES=OFF \
        -DUSE_EXTERNAL_NLOHMANN_JSON=ON \
    && cmake --build /tmp/librealsense/build --parallel "${BUILD_JOBS}" \
    && cmake --install /tmp/librealsense/build \
    && install -Dm644 /tmp/librealsense/config/99-realsense-libusb.rules \
        /opt/cam_node/99-realsense-libusb.rules \
    && ldconfig \
    && rm -rf /tmp/librealsense

# The runtime images copy /usr/local/lib. aruco only ships in the large
# libopencv-contrib package (Qt, Tesseract, HDF5), so its one library goes
# along this way. It needs only core, imgproc and calib3d.
RUN cp -L "/usr/lib/$(gcc -dumpmachine)/libopencv_aruco.so.406" /usr/local/lib/

WORKDIR /src/cam_node


# cam_node with OpenCV DNN only.
FROM build-base AS build-cpu

COPY CMakeLists.txt ./
COPY include/ ./include/
COPY src/ ./src/
# Contexts from compose.inference.yaml; same relative paths as in the repo.
COPY --from=rerun . /src/rerun/
COPY --from=comm . /src/comm/
ARG BUILD_JOBS=2
# ON links the Rerun SDK (used when RERUN_HOST is set). OFF leaves it out.
ARG RERUN=ON
# build/ is a BuildKit cache kept between builds. Arrow and Rerun compile once.
# Later builds only recompile changed cam_node files. It is not in the image.
# Each backend has its own cache id, so switching does not reconfigure the other.
RUN --mount=type=cache,id=cam-node-build-cpu,target=/src/cam_node/build,sharing=locked \
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTENSORRT=OFF \
        -DCAM_NODE_RERUN="${RERUN}" \
        -DCAM_NODE_BUILD_TESTS=OFF \
        -DCAM_NODE_OUTPUT_DIR=/opt/cam_node/bin \
    && cmake --build build --parallel "${BUILD_JOBS}"


# cam_node with the TensorRT backend.
FROM build-base AS build-gpu

ARG CUDA_VERSION
ARG TENSORRT_VERSION
ARG CUDA_KEYRING_URL
ADD ${CUDA_KEYRING_URL} /tmp/cuda-keyring.deb
# Headers and link libraries for the TensorRT backend.
# - Installed before the sources are copied, so source edits do not reinstall them.
# - nvcc is only here so CMake finds the CUDA toolkit.
# - The -dev packages are several GB. They stay in this stage.
RUN cuda="$(echo "${CUDA_VERSION}" | tr . -)" \
    && dpkg -i /tmp/cuda-keyring.deb \
    && apt-get update \
    && apt-get install -y --no-install-recommends \
        "cuda-nvcc-${cuda}" "cuda-cudart-dev-${cuda}" \
        "libnvinfer10=${TENSORRT_VERSION}" \
        "libnvinfer-headers-dev=${TENSORRT_VERSION}" \
        "libnvinfer-safe-headers-dev=${TENSORRT_VERSION}" \
        "libnvinfer-dev=${TENSORRT_VERSION}" \
        "libnvonnxparsers10=${TENSORRT_VERSION}" \
        "libnvonnxparsers-dev=${TENSORRT_VERSION}" \
    && rm -rf /var/lib/apt/lists/* /tmp/cuda-keyring.deb
ENV PATH="/usr/local/cuda-${CUDA_VERSION}/bin:${PATH}"

COPY CMakeLists.txt ./
COPY include/ ./include/
COPY src/ ./src/
# Contexts from compose.inference.yaml; same relative paths as in the repo.
COPY --from=rerun . /src/rerun/
COPY --from=comm . /src/comm/
ARG BUILD_JOBS=2
# ON links the Rerun SDK (used when RERUN_HOST is set). OFF leaves it out.
ARG RERUN=ON
# Same BuildKit cache as build-cpu, under its own id.
RUN --mount=type=cache,id=cam-node-build-gpu,target=/src/cam_node/build,sharing=locked \
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTENSORRT=ON \
        -DCAM_NODE_RERUN="${RERUN}" \
        -DCAM_NODE_BUILD_TESTS=OFF \
        -DCAM_NODE_OUTPUT_DIR=/opt/cam_node/bin \
    && cmake --build build --parallel "${BUILD_JOBS}"


# Sources for the test stages. Not part of any image.
# - Built on build-base, not build-cpu: no Rerun, so Arrow is not compiled.
# - Live tests are compiled too, as a compile check. Only test-runner runs them.
FROM build-base AS test-base

# clang-tidy for the test stage, same major version as prek.toml.
# - A PyPI wheel: Ubuntu 24.04 ships only clang-tidy 18.
# - Installed before the sources, so a source change does not download it again.
ARG CLANG_TIDY_VERSION=23.1.6
RUN apt-get update \
    && apt-get install -y --no-install-recommends python3-venv \
    && rm -rf /var/lib/apt/lists/* \
    && python3 -m venv /opt/clang-tidy \
    && /opt/clang-tidy/bin/pip install --no-cache-dir "clang-tidy==${CLANG_TIDY_VERSION}" \
    && ln -s /opt/clang-tidy/bin/clang-tidy /usr/local/bin/clang-tidy

COPY CMakeLists.txt ./
COPY include/ ./include/
COPY src/ ./src/
COPY tests/ ./tests/
COPY config/ ./config/
COPY --from=comm . /src/comm/
ARG BUILD_JOBS=2


# Unit tests and clang-tidy during the build. A failing test or any clang-tidy
# warning fails the build.
# Run with scripts/test.sh. docker compose build never builds this stage.
# - Builds every target, so cam_node gets a compile check too.
# - clang-tidy checks every src/ file in the compile database. Files this build
#   skips, TensorRT and the Rerun viewer, are not checked.
# - Unchanged inputs skip the step as CACHED, which means it passed before.
FROM test-base AS test

# Contents of the repo's root .clang-tidy, outside this build context.
# scripts/test.sh passes it.
ARG CLANG_TIDY_CONFIG
RUN --mount=type=cache,id=cam-node-build-test,target=/src/cam_node/build,sharing=locked \
    test -n "${CLANG_TIDY_CONFIG}" \
        || { echo "CLANG_TIDY_CONFIG not set. Run scripts/test.sh." >&2; exit 1; } \
    && cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTENSORRT=OFF \
        -DCAM_NODE_RERUN=OFF -DCAM_NODE_BUILD_TESTS=ON -DCAM_NODE_LIVE_TESTS=ON \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    && cmake --build build --parallel "${BUILD_JOBS}" \
    && ctest --test-dir build -LE live --output-on-failure \
    && sed -n 's|.*"file": "\(/src/cam_node/src/[^"]*\.cpp\)".*|\1|p' \
        build/compile_commands.json \
    | sort -u \
    | xargs -P "${BUILD_JOBS}" -n 1 clang-tidy -p build --quiet \
        --config="${CLANG_TIDY_CONFIG}" --warnings-as-errors='*'


# Unit and live tests when the container runs. Used by compose.test.yaml.
# - The build stays in the image, unlike the test stage's cache mount.
# - Each compose service picks its tests with a ctest label filter.
# - The default runs unit tests only, so it is safe without a camera.
FROM test-base AS test-runner

RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTENSORRT=OFF \
        -DCAM_NODE_RERUN=OFF -DCAM_NODE_BUILD_TESTS=ON -DCAM_NODE_LIVE_TESTS=ON \
    && cmake --build build --parallel "${BUILD_JOBS}"
CMD ["ctest", "--test-dir", "build", "-LE", "live", "--output-on-failure"]


# Runtime libraries of the build dependencies.
FROM ubuntu:24.04 AS runtime-base

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates \
        libopencv-core406t64 libopencv-imgproc406t64 libopencv-dnn406t64 \
        libopencv-calib3d406t64 \
        libfmt9 libusb-1.0-0 libudev1 libssl3t64 libprotobuf32t64 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /opt/cam_node
# Settings come from env vars, see .env.example.
ENTRYPOINT ["/opt/cam_node/bin/cam_node"]
CMD ["run"]


# Final CPU image. CAM_NODE_INFERENCE=cpu in compose.inference.yaml.
FROM runtime-base AS runtime-cpu

# RealSense libraries, cam_node and the udev rules.
COPY --from=build-cpu /usr/local/lib/ /usr/local/lib/
COPY --from=build-cpu /opt/cam_node/ /opt/cam_node/
RUN ldconfig


# Final GPU image. CAM_NODE_INFERENCE=gpu in compose.inference.yaml.
FROM runtime-base AS runtime-gpu

ARG CUDA_VERSION
ARG TENSORRT_VERSION
ARG CUDA_KEYRING_URL
ADD ${CUDA_KEYRING_URL} /tmp/cuda-keyring.deb
# TensorRT runtime, ONNX parser and the CUDA runtime library. Nothing else.
RUN cuda="$(echo "${CUDA_VERSION}" | tr . -)" \
    && dpkg -i /tmp/cuda-keyring.deb \
    && apt-get update \
    && apt-get install -y --no-install-recommends \
        "cuda-cudart-${cuda}" \
        "libnvinfer10=${TENSORRT_VERSION}" \
        "libnvonnxparsers10=${TENSORRT_VERSION}" \
    && rm -rf /var/lib/apt/lists/* /tmp/cuda-keyring.deb

# Read by the NVIDIA Container Toolkit. The NVIDIA base image used to set them.
ENV NVIDIA_VISIBLE_DEVICES=all
ENV NVIDIA_DRIVER_CAPABILITIES=compute,utility

# RealSense libraries, cam_node and the udev rules.
COPY --from=build-gpu /usr/local/lib/ /usr/local/lib/
COPY --from=build-gpu /opt/cam_node/ /opt/cam_node/
RUN ldconfig
