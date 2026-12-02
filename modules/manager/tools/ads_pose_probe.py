#!/usr/bin/env python3
"""Prints ST_RobotPose from the robot PLC over ADS, using pyads.

Independent cross-check for bin/ads_pose_probe: different ADS stack (pyads)
and its own decoding. If this works and the C++ probe doesn't, the bug is in
our code; if neither works, check the AMS route and PLC configuration.

    pip install pyads
    python3 tools/ads_pose_probe.py [--robot config/robots/kuka_kr10_r1100.json]

- PLC address and symbol from the robot file, the manager's AMS Net ID from
  MANAGER_AMS_NET_ID. Flags override them.
- --robot defaults to the only file in config/robots/.
- Needs a static AMS route on the PLC for this machine (AMS Net ID + IP).
- Linux/macOS only (pyads sets the AMS Net ID there).
"""

import argparse
import json
import os
import struct
import time
from pathlib import Path

import pyads
from pyads.pyads_ex import adsGetSymbolInfo

# ST_RobotPose: nCycle UDINT, then 12 LREALs (TCP xyz, TCP abc, 6 joints).
DOUBLES = struct.Struct("<12d")
PACKED_SIZE = 4 + DOUBLES.size  # 100: pack_mode 1
ALIGNED_SIZE = 8 + DOUBLES.size  # 104: 4 padding bytes after nCycle


ROBOTS_DIR = Path(__file__).resolve().parent.parent / "config" / "robots"


def default_robot():
    files = sorted(ROBOTS_DIR.glob("*.json"))
    if len(files) != 1:
        raise SystemExit(f"Found {len(files)} robot files in {ROBOTS_DIR}. Pass --robot.")
    return files[0]


def load_plc(path: Path):
    # Robot file: plc {ip, net_id, port, symbol}.
    return json.loads(path.read_text())["plc"]


def decode(raw: bytes):
    if len(raw) not in (PACKED_SIZE, ALIGNED_SIZE):
        raise ValueError(
            f"Unexpected ST_RobotPose size {len(raw)} bytes; "
            f"expected {PACKED_SIZE} (packed) or {ALIGNED_SIZE} (aligned)"
        )
    (cycle,) = struct.unpack_from("<I", raw, 0)
    values = DOUBLES.unpack_from(raw, len(raw) - DOUBLES.size)
    return cycle, values[0:3], values[3:6], values[6:12]


def fmt(values, width=9):
    return " ".join(f"{v:{width}.3f}" for v in values)


def connect(args):
    plc = pyads.Connection(args.plc_net_id, args.port, args.plc_ip)
    plc.open()  # Adds the local route to the PLC on Linux/macOS.
    # pyads has no public symbol-size call; this is what get_symbol uses.
    size = adsGetSymbolInfo(plc._port, plc._adr, args.symbol).size
    print(f"{args.symbol}: {size} bytes "
          f"({'packed' if size == PACKED_SIZE else 'aligned' if size == ALIGNED_SIZE else 'UNEXPECTED'})")
    return plc, size


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--robot", type=Path, help="robot file (default: the only one in config/robots/)")
    parser.add_argument("--symbol", help="PLC path of ST_RobotPose (default: plc.symbol)")
    parser.add_argument("--plc-ip", help="(default: plc.ip)")
    parser.add_argument("--plc-net-id", help="(default: plc.net_id)")
    parser.add_argument("--port", type=int, help="AMS port, 852 = PLC runtime 2 (default: plc.port)")
    parser.add_argument("--manager-ams-net-id",
                        help="AMS Net ID of this machine, must match the PLC route (default: MANAGER_AMS_NET_ID)")
    parser.add_argument("--rate", type=float, default=10.0, help="polls per second (default 10)")
    parser.add_argument("--raw", action="store_true", help="also print the raw bytes")
    args = parser.parse_args()

    plc_config = load_plc(args.robot or default_robot())
    args.symbol = args.symbol or plc_config["symbol"]
    args.plc_ip = args.plc_ip or plc_config["ip"]
    args.plc_net_id = args.plc_net_id or plc_config["net_id"]
    args.port = args.port or plc_config["port"]
    args.manager_ams_net_id = args.manager_ams_net_id or os.environ.get("MANAGER_AMS_NET_ID")
    if not args.manager_ams_net_id:
        raise SystemExit("Set MANAGER_AMS_NET_ID (see .env.example) or pass --manager-ams-net-id.")

    pyads.open_port()
    pyads.set_local_address(args.manager_ams_net_id)
    print(f"Connecting to {args.plc_ip} ({args.plc_net_id}) port {args.port} "
          f"as {args.manager_ams_net_id}, symbol {args.symbol}")

    plc, size, previous = None, 0, None
    period = 1.0 / args.rate
    try:
        while True:
            started = time.monotonic()
            try:
                if plc is None:
                    plc, size = connect(args)
                raw = bytes(plc.read_by_name(args.symbol, pyads.PLCTYPE_BYTE * size))
                cycle, tcp, abc, joints = decode(raw)
                step = 0 if previous is None else (cycle - previous) & 0xFFFFFFFF
                previous = cycle
                print(f"cycle {cycle:>10} (+{step:<4}) tcp [{fmt(tcp)}] "
                      f"abc [{fmt(abc)}] joints [{fmt(joints, 8)}]", flush=True)
                if args.raw:
                    print("  raw", raw.hex(" "), flush=True)
            except pyads.ADSError as error:
                print(f"ADS failed, reconnecting: {error}", flush=True)
                if plc is not None:
                    plc.close()
                plc, previous = None, None
            time.sleep(max(0.0, period - (time.monotonic() - started)))
    except KeyboardInterrupt:
        pass
    finally:
        if plc is not None:
            plc.close()


if __name__ == "__main__":
    main()
