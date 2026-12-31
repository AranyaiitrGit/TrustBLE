#!/usr/bin/env python3
"""Zero-trust gateway (Stage 4 precursor, UART transport).

Verifies AES-CMAC tags with the provisioned demo key, enforces counter
freshness + nonce uniqueness, then runs replay/tamper/forgery self-tests
on the last genuine message. Later the same payload/tag format moves to BLE.

The last accepted counter and recent nonces are kept on disk (replay_state.py),
so a restarted gateway still rejects captured reports.
"""
import argparse
import os
import re
import struct
import sys
import serial
from cryptography.hazmat.primitives.cmac import CMAC
from cryptography.hazmat.primitives.ciphers import algorithms

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from replay_state import DEFAULT_PATH, ReplayState  # noqa: E402

DEV_KEY = b"TrustBLEDevKey01"  # DEMO ONLY - must match firmware DEV_KEY
ATTACKER_KEY = b"AttackerKey00001"
EXPECTED_AES_VEC = "69c4e0d86a7b0430d8cdb78070b4c55a"
MSG_RE = re.compile(r"MSG ctr=(\d+) data=([0-9a-fA-F]+) tag=([0-9a-fA-F]+)")


def cmac_tag(key: bytes, data: bytes) -> bytes:
    c = CMAC(algorithms.AES(key))
    c.update(data)
    return c.finalize()


class Gateway:
    def __init__(self, state_path: str = DEFAULT_PATH):
        self.state = ReplayState(state_path)

    def verify(self, ctr: int, data: bytes, tag: bytes, key: bytes = DEV_KEY):
        """Return (accepted, reason). State updates only on acceptance."""
        if len(data) != 20 or len(tag) != 16:
            return False, "bad length"
        if cmac_tag(key, data) != tag:
            return False, "CMAC tag mismatch"
        # Only the counter inside the payload is covered by the tag; `ctr` may
        # come from unauthenticated text (the UART "ctr=" field).
        if ctr != struct.unpack_from("<I", data, 0)[0]:
            return False, "counter does not match payload"
        if ctr <= self.state.last_ctr:
            return False, f"stale/replayed counter {ctr} <= {self.state.last_ctr}"
        nonce = data[4:12]
        if self.state.seen(nonce):
            return False, "replayed nonce"
        try:
            self.state.accept(ctr, nonce)
        except OSError as e:
            return False, f"cannot save replay state: {e}"
        return True, "ok"

    CLASSES = {0: "NORMAL", 1: "IMBALANCE", 2: "MISALIGNMENT", 3: "BEARING", 4: "SENSOR_FAULT"}
    FLAGS = {0x01: "ACCEL_FAULT", 0x02: "TEMP_FAULT", 0x04: "WATCHDOG_RESET",
             0x08: "BASELINE", 0x10: "COIN_ON"}

    @staticmethod
    def decode(data: bytes):
        ctr, = struct.unpack_from("<I", data, 0)
        temp_x100, vib_mg = struct.unpack_from("<hH", data, 13)
        return {
            "counter": ctr,
            "status": Gateway.CLASSES.get(data[12], f"CLASS{data[12]}"),
            "temp_c": temp_x100 / 100.0,
            "vib_rms_mg": vib_mg,
            "confidence_pct": data[17],
            "dominant_freq_hz": data[18] * 2,
            "flags": [n for b, n in Gateway.FLAGS.items() if data[19] & b],
        }


def parse(line: str):
    m = MSG_RE.search(line)
    if not m:
        return None
    return int(m.group(1)), bytes.fromhex(m.group(2)), bytes.fromhex(m.group(3))


def read_serial(port: str, duration: float, state_path: str = DEFAULT_PATH):
    gw = Gateway(state_path)
    last_genuine = None
    accepted = 0
    feat_total = 0
    feat_match = 0
    with serial.Serial(port, 115200, timeout=0.5) as ser:
        ser.reset_input_buffer()
        buf = b""
        import time
        start = time.time()
        while time.time() - start < duration:
            chunk = ser.read(4096)
            if not chunk:
                continue
            buf += chunk
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode(errors="replace").strip()
                if line.startswith("FEAT "):
                    feat_total += 1
                    m = re.search(r"class=(\d+) expect=(\d+)", line)
                    tag = ""
                    if m:
                        match = m.group(1) == m.group(2)
                        feat_match += match
                        tag = " MATCH" if match else " MISMATCH"
                    print(f"{line}{tag}")
                elif line.startswith("DEVICE_ID="):
                    print(f"DEVICE {line}")
                elif line.startswith("AES_TEST_VEC="):
                    got = line.split("=", 1)[1].strip().lower()
                    verdict = "PASS" if got == EXPECTED_AES_VEC else "FAIL"
                    print(f"HARDWARE_AES_VEC {verdict} got={got} expected={EXPECTED_AES_VEC}")
                elif line.startswith("MSG "):
                    parsed = parse(line)
                    if not parsed:
                        continue
                    ctr, data, tag = parsed
                    ok, reason = gw.verify(ctr, data, tag)
                    info = gw.decode(data)
                    if ok:
                        accepted += 1
                        last_genuine = (ctr, data, tag)
                        print(f"ACCEPT ctr={ctr} {info}")
                    else:
                        print(f"REJECT ctr={ctr} reason={reason} {info}")
    print(f"--- accepted {accepted} genuine messages")
    if feat_total:
        print(f"--- FFT classifier vs mock truth: {feat_match}/{feat_total} match")
    return gw, last_genuine


def attack_tests(gw: Gateway, genuine):
    if genuine is None:
        print("ATTACK_TESTS skipped: no genuine message captured")
        return
    ctr, data, tag = genuine
    results = []

    # 1. Replay the genuine message verbatim.
    ok, reason = gw.verify(ctr, data, tag)
    results.append(("REPLAY", not ok, reason))

    # 2. Tamper: flip status/temp bytes, keep original tag.
    tampered = bytearray(data)
    tampered[12] ^= 0x01
    ok, reason = gw.verify(ctr + 1, bytes(tampered), tag)
    results.append(("TAMPER", not ok, reason))

    # 3. Forgery: fresh counter/nonce, tag made with attacker key.
    forged = bytearray(data)
    struct.pack_into("<I", forged, 0, ctr + 100)
    forged[4:12] = b"\xde\xad\xbe\xef\xca\xfe\xba\xbe"
    forged[12] = 1  # fake FAULT alert
    forged_tag = cmac_tag(ATTACKER_KEY, bytes(forged))
    ok, reason = gw.verify(ctr + 100, bytes(forged), forged_tag)
    results.append(("FORGERY", not ok, reason))

    print("--- attack self-tests (all must REJECT)")
    all_pass = True
    for name, rejected, reason in results:
        all_pass &= rejected
        print(f"{name}: {'REJECTED (pass)' if rejected else 'ACCEPTED (FAIL)'} [{reason}]")
    print(f"ATTACK_TESTS {'PASS' if all_pass else 'FAIL'}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--duration", type=float, default=12.0)
    ap.add_argument("--state", default=DEFAULT_PATH, help="replay-protection state file")
    args = ap.parse_args()
    gw, last = read_serial(args.port, args.duration, args.state)
    attack_tests(gw, last)


if __name__ == "__main__":
    main()
