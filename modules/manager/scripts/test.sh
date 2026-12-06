#!/usr/bin/env bash

# Unit tests and clang-tidy in Docker. Any host.
# - Fail test or warning: fail build.
# - CACHED: passed before. Rerun: --no-cache-filter test
# Extra args go to docker build.

set -euo pipefail

project_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$project_dir"

command -v docker >/dev/null || { echo "Docker is required." >&2; exit 1; }

# Shell, then .env, then 2. Same as compose, cache stays shared.
jobs="${BUILD_JOBS:-}"
if [[ -z "$jobs" && -f .env ]]; then
    jobs="$(sed -n 's/^BUILD_JOBS=//p' .env | tail -n 1)"
fi
jobs="${jobs:-2}"

# Root clang-tidy config. Outside build context.
clang_tidy_config=../../.clang-tidy
[[ -f "$clang_tidy_config" ]] || { echo "Missing $clang_tidy_config" >&2; exit 1; }

# rerun context unused, but needed for build stage COPY.
# cacheonly: run stage, keep no image.
docker build --target test \
    --output type=cacheonly \
    --build-context rerun=../rerun \
    --build-context comm=../comm \
    --build-arg BUILD_JOBS="$jobs" \
    --build-arg CLANG_TIDY_CONFIG="$(cat "$clang_tidy_config")" \
    --progress=plain \
    "$@" .
