#!/usr/bin/env bash

# Unit tests and clang-tidy for each module, the same way CI runs them.
#   scripts/check.sh              # every module
#   scripts/check.sh manager      # one or more modules by directory name
# - Runs the test-<module>-unit and lint-<module> services of each compose.test.yaml.

set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"

command -v docker >/dev/null || { echo "Docker is required." >&2; exit 1; }

modules=("$@")
(( ${#modules[@]} )) || modules=(manager cam_node)

for module in "${modules[@]}"; do
    compose_file="$root/modules/$module/compose.test.yaml"
    [[ -f "$compose_file" ]] || { echo "No compose.test.yaml for module: $module" >&2; exit 1; }

    # Service names use dashes, directory names underscores.
    service="${module//_/-}"
    docker compose -f "$compose_file" run --rm "test-$service-unit"
    docker compose -f "$compose_file" run --rm "lint-$service"
done
