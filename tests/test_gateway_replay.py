"""Host-side tests: a restarted gateway rejects replayed reports.

    python3 -m unittest discover -s tests -v
"""
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

GATEWAY = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "gateway")
sys.path.insert(0, GATEWAY)
import receiver  # noqa: E402
import replay_state  # noqa: E402

# Runs one gateway process: verify the report on the command line, print the result.
ONE_SHOT = """
import struct, sys
sys.path.insert(0, sys.argv[1])
from receiver import Gateway
data, tag = bytes.fromhex(sys.argv[3]), bytes.fromhex(sys.argv[4])
ok, reason = Gateway(sys.argv[2]).verify(struct.unpack_from("<I", data)[0], data, tag)
print("ACCEPT" if ok else "REJECT", reason)
"""


def report(ctr, nonce=None):
    data = bytearray(20)
    struct.pack_into("<I", data, 0, ctr)
    data[4:12] = nonce or os.urandom(8)
    data = bytes(data)
    return ctr, data, receiver.cmac_tag(receiver.DEV_KEY, data)


class ReplayPersistence(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.path = os.path.join(self.dir.name, "state.json")

    def gateway(self):
        gw = receiver.Gateway(self.path)
        self.addCleanup(gw.state.close)
        return gw

    def restart(self, gw):
        gw.state.close()
        return self.gateway()

    def test_separate_process_rejects_replay(self):
        _, data, tag = report(7)

        def run():
            return subprocess.run(
                [sys.executable, "-c", ONE_SHOT, GATEWAY, self.path, data.hex(), tag.hex()],
                capture_output=True, text=True, check=True).stdout.splitlines()[-1]

        self.assertEqual(run(), "ACCEPT ok")
        self.assertEqual(run(), "REJECT stale/replayed counter 7 <= 7")

    def test_restart_rejects_every_captured_report(self):
        gw = self.gateway()
        captured = [report(c) for c in (0, 1, 2, 300)]  # gap: board reset
        for msg in captured:
            self.assertTrue(gw.verify(*msg)[0])
        gw = self.restart(gw)
        for msg in captured:
            self.assertFalse(gw.verify(*msg)[0])
        self.assertTrue(gw.verify(*report(301))[0])

    def test_restart_remembers_nonces(self):
        gw = self.gateway()
        nonce = b"\x11" * 8
        self.assertTrue(gw.verify(*report(1, nonce))[0])
        gw = self.restart(gw)
        self.assertEqual(gw.verify(*report(2, nonce)), (False, "replayed nonce"))

    def test_counter_must_match_signed_payload(self):
        gw = self.gateway()
        _, data, tag = report(5)
        self.assertEqual(gw.verify(1000, data, tag), (False, "counter does not match payload"))
        self.assertEqual(gw.state.last_ctr, -1)

    def test_nonce_history_is_bounded(self):
        with mock.patch.object(replay_state, "NONCE_HISTORY", 4):
            gw = self.gateway()
            for c in range(10):
                self.assertTrue(gw.verify(*report(c))[0])
            gw = self.restart(gw)
            self.assertEqual(len(gw.state._nonces), 4)
            self.assertEqual(gw.state.last_ctr, 9)

    def test_failed_save_rejects_and_keeps_old_state(self):
        gw = self.gateway()
        self.assertTrue(gw.verify(*report(1))[0])
        with mock.patch.object(replay_state.os, "replace", side_effect=OSError("disk full")):
            self.assertFalse(gw.verify(*report(2))[0])
        self.assertEqual(gw.state.last_ctr, 1)
        self.assertEqual(self.restart(gw).state.last_ctr, 1)

    def test_damaged_state_stops_the_gateway(self):
        for junk in ("", "{", '{"last_ctr": "9", "nonces": []}', "[]"):
            with open(self.path, "w") as f:
                f.write(junk)
            with self.assertRaises(RuntimeError, msg=repr(junk)):
                receiver.Gateway(self.path)

    def test_second_gateway_on_same_state_is_refused(self):
        self.gateway()
        with self.assertRaises(RuntimeError):
            receiver.Gateway(self.path)


if __name__ == "__main__":
    unittest.main()
