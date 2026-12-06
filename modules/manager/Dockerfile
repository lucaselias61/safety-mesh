# Plain Ubuntu. compose.yaml picks the runtime stage with build.target.
# BuildKit stages:
# - build-base: compilers and the libraries from scripts/ubuntu-24.04-packages.txt.
# - build: manager and ads_pose_probe.
# - test-base, test, test-runner: unit and live tests, clang-tidy. Not part of any image.
# - runtime: runtime libraries and the two binaries. The final image.


FROM ubuntu:24.04 AS build-base

ENV DEBIAN_FRONTEND=noninteractive

# Build dependencies pinned in the file shared with the native installer.
# ca-certificates: CMake downloads the Beckhoff ADS library and the Rerun SDK.
COPY scripts/ubuntu-24.04-packages.txt /tmp/ubuntu-24.04-packages.txt
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        $(sed 's/#.*//' /tmp/ubuntu-24.04-packages.txt) \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/* /tmp/ubuntu-24.04-packages.txt

WORKDIR /src/manager


# manager and ads_pose_probe.
FROM build-base AS build

COPY CMakeLists.txt ./
COPY include/ ./include/
COPY src/ ./src/
COPY tools/ ./tools/
# Contexts from compose.yaml. 
COPY --from=rerun . /src/rerun/
COPY --from=comm . /src/comm/
# Parallel compile jobs. around 1-2 GB RAM each.
ARG BUILD_JOBS=2
# ON links the Rerun SDK (used when RERUN_HOST is set). OFF leaves it out.
ARG RERUN=ON
# build/ is a BuildKit cache.
# - Arrow and Rerun compile once.
# - Later builds only recompile changed files.
RUN --mount=type=cache,id=manager-build,target=/src/manager/build,sharing=locked \
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
        -DMANAGER_RERUN="${RERUN}" \
        -DMANAGER_BUILD_TESTS=OFF \
        -DMANAGER_OUTPUT_DIR=/opt/manager/bin \
    && cmake --build build --parallel "${BUILD_JOBS}"


# Sources for the test stages. 
# - Built on build-base, no Rerun, so Arrow is not compiled.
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
COPY tools/ ./tools/
COPY tests/ ./tests/
COPY --from=comm . /src/comm/
ARG BUILD_JOBS=2


# Unit tests and clang-tidy during the build. A failing test or any clang-tidy
# warning fails the build.
# Run with scripts/test.sh. 
# - clang-tidy checks every src/ file in the compile database. viewer_sink.cpp
#   is only built with Rerun, so it is not checked.
# - Unchanged inputs skip the step as CACHED.
FROM test-base AS test

# Contents of the repo's root .clang-tidy, outside this build context.
ARG CLANG_TIDY_CONFIG
RUN --mount=type=cache,id=manager-build-test,target=/src/manager/build,sharing=locked \
    test -n "${CLANG_TIDY_CONFIG}" \
        || { echo "CLANG_TIDY_CONFIG not set. Run scripts/test.sh." >&2; exit 1; } \
    && cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
        -DMANAGER_RERUN=OFF -DMANAGER_BUILD_TESTS=ON -DMANAGER_LIVE_TESTS=ON \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    && cmake --build build --parallel "${BUILD_JOBS}" \
    && ctest --test-dir build -LE live --output-on-failure \
    && sed -n 's|.*"file": "\(/src/manager/src/[^"]*\.cpp\)".*|\1|p' \
        build/compile_commands.json \
    | sort -u \
    | xargs -P "${BUILD_JOBS}" -n 1 clang-tidy -p build --quiet \
        --config="${CLANG_TIDY_CONFIG}" --warnings-as-errors='*'


# Unit and live tests when the container runs. Used by compose.test.yaml.
# - The build stays in the image, unlike the test stage's cache mount.
FROM test-base AS test-runner

RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
        -DMANAGER_RERUN=OFF -DMANAGER_BUILD_TESTS=ON -DMANAGER_LIVE_TESTS=ON \
    && cmake --build build --parallel "${BUILD_JOBS}"
CMD ["ctest", "--test-dir", "build", "-LE", "live", "--output-on-failure"]


# Final image: runtime libraries, manager and ads_pose_probe.
FROM ubuntu:24.04 AS runtime

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends libfmt9 libprotobuf32t64 \
    && rm -rf /var/lib/apt/lists/*

COPY --from=build /opt/manager/ /opt/manager/
WORKDIR /opt/manager
ENTRYPOINT ["/opt/manager/bin/manager"]
CMD ["run"]
