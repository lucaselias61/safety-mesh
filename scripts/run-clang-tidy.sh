#!/usr/bin/env bash

# clang-tidy on every .cpp file under one directory, taken from the compile database.
#   run-clang-tidy.sh <src-dir> [build-dir]
# - Any warning fails the run.
# - Config from CLANG_TIDY_CONFIG_FILE, default /src/.clang-tidy, the repo's root file.

set -euo pipefail

src_dir="$(realpath "${1:?Usage: run-clang-tidy.sh <src-dir> [build-dir]}")"
build_dir="${2:-build}"
config="${CLANG_TIDY_CONFIG_FILE:-/src/.clang-tidy}"
database="$build_dir/compile_commands.json"

[[ -f "$database" ]] || { echo "Missing $database" >&2; exit 1; }
[[ -f "$config" ]] || { echo "Missing $config" >&2; exit 1; }

# Absolute paths in the database, so match on the resolved src_dir.
mapfile -t files < <(
    sed -n "s|.*\"file\": \"\(${src_dir}/[^\"]*\.cpp\)\".*|\1|p" "$database" | sort -u
)
(( ${#files[@]} )) || { echo "No files under $src_dir in $database" >&2; exit 1; }

echo "clang-tidy: ${#files[@]} files under $src_dir"
printf '%s\n' "${files[@]}" \
    | xargs -P "$(nproc)" -n 1 clang-tidy -p "$build_dir" --quiet \
        --config-file="$config" --warnings-as-errors='*'
