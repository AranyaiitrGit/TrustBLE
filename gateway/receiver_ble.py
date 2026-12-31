#!/usr/bin/env python3
"""Zero-trust gateway over BLE.

Transport: gatttool (raw ATT) instead of bleak/BlueZ. Reason: on this host,
BlueZ/bleak service discovery hangs against the Cordio ATT server (HCI
connects, discovery never completes), while raw ATT via gatttool and an
Android central (nRF Connect) both work. Notifications arrive as a 20-byte
payload followed by a 16-byte CMAC tag on the WP data characteristic
(value handle 0x0202, CCCD 0x0203 - see svc_wp.h in the Cordio profiles).

  python3 receiver_ble.py --addr XX:XX:XX:XX:XX:XX --duration 25
"""
import argparse
import os
import re
import select
import struct
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from receiver import DEFAULT_PATH, Gateway, attack_tests  # noqa: E402

CCCD_HANDLE = "0x0203"  # WP_DAT_CH_CCC_HDL
NOTIF_RE = re.compile(r"Notification handle = 0x[0-9a-fA-F]+ value: ([0-9a-f ]+)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--addr", required=True, help="BLE address of your board (XX:XX:XX:XX:XX:XX)")
    ap.add_argument("--duration", type=float, default=25.0)
    ap.add_argument("--state", default=DEFAULT_PATH, help="replay-protection state file")
    args = ap.parse_args()

    gw = Gateway(args.state)
    state = {"pending": None, "accepted": 0, "last": None}

    def handle_notification(data):
        if len(data) == 20:
            state["pending"] = data
        elif len(data) == 16 and state["pending"] is not None:
            payload, tag = state["pending"], data
            state["pending"] = None
            ctr, = struct.unpack_from("<I", payload, 0)
            ok, reason = gw.verify(ctr, payload, tag)
            info = gw.decode(payload)
            if ok:
                state["accepted"] += 1
                state["last"] = (ctr, payload, tag)
                print(f"ACCEPT (BLE) {info}", flush=True)
            else:
                print(f"REJECT (BLE) ctr={ctr} reason={reason} {info}", flush=True)
        else:
            print(f"UNEXPECTED notification len={len(data)}: {data.hex()}", flush=True)

    proc = subprocess.Popen(
        ["gatttool", "-b", args.addr, "-I"],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT, text=True, bufsize=0,
    )
    try:
        proc.stdin.write("connect\n"); proc.stdin.flush()
        time.sleep(3)
        proc.stdin.write(f"char-write-req {CCCD_HANDLE} 0100\n"); proc.stdin.flush()
        print("Notifications enabled; listening...", flush=True)

        fd = proc.stdout.fileno()
        buf = ""
        deadline = time.time() + args.duration
        while time.time() < deadline:
            r, _, _ = select.select([fd], [], [], 0.5)
            if not r:
                continue
            chunk = os.read(fd, 4096).decode(errors="replace")
            if not chunk:
                break
            buf += chunk
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                m = NOTIF_RE.search(line)
                if m:
                    handle_notification(bytes.fromhex(m.group(1).replace(" ", "")))
        try:
            proc.stdin.write("disconnect\n"); proc.stdin.flush()
            time.sleep(1)
            proc.stdin.write("exit\n"); proc.stdin.flush()
            time.sleep(1)
        except BrokenPipeError:
            pass
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()

    print(f"--- accepted {state['accepted']} genuine BLE messages")
    attack_tests(gw, state["last"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
