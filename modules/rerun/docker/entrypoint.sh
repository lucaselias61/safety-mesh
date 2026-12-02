#!/bin/sh

# Starts the Rerun viewer and sends it the camera layout (tools/blueprint.py).
#
# - CAMERA_SERIALS lists the serials of the cameras on this host, comma separated.
# - Empty CAMERA_SERIALS keeps the viewer's default layout.
# - The viewer loses the layout on restart, so it is sent on every start.

set -eu

if [ -n "${CAMERA_SERIALS:-}" ]; then
    # Subshell so the sender is reparented to tini (init: true), which reaps it. rerun does not.
    # Unquoted to pass one argument per serial.
    # shellcheck disable=SC2046
    (python3 /opt/rerun/blueprint.py $(echo "$CAMERA_SERIALS" | tr ',' ' ') \
        --wait 30 --url "rerun+http://localhost:${RERUN_PORT:-9876}/proxy" &)
else
    echo "CAMERA_SERIALS not set, using the default layout."
fi

exec rerun "$@"
