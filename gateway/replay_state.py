"""On-disk replay-protection state: last accepted counter and recent nonces.

The counter alone rejects every older report, so only the most recent
NONCE_HISTORY nonces are kept; the file stays small however long it runs.
"""
import fcntl
import json
import os
from collections import deque

NONCE_HISTORY = 4096
DEFAULT_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "gateway_state.json")


class ReplayState:
    def __init__(self, path: str = DEFAULT_PATH):
        self.path = os.path.abspath(path)
        # One gateway per state file: two would overwrite each other's counter.
        self._lock = open(self.path + ".lock", "w")
        try:
            fcntl.flock(self._lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            self._lock.close()
            raise RuntimeError(f"another gateway is already using {self.path}") from None
        self.last_ctr = -1
        self._nonces = deque(maxlen=NONCE_HISTORY)
        try:
            self._load()
        except BaseException:
            self._lock.close()
            raise

    def _load(self):
        try:
            with open(self.path, "r", encoding="utf-8") as f:
                raw = f.read()
        except FileNotFoundError:
            print(f"REPLAY_STATE new: {self.path} (first report accepted sets the baseline)")
            return
        # A damaged file must stop the gateway: starting empty would reopen replay.
        try:
            data = json.loads(raw)
            last_ctr = data["last_ctr"]
            nonces = [bytes.fromhex(n) for n in data["nonces"]]
            if type(last_ctr) is not int:
                raise ValueError("last_ctr is not an integer")
        except (ValueError, KeyError, TypeError) as e:
            raise RuntimeError(f"replay state {self.path} is damaged: {e}") from e
        self.last_ctr = last_ctr
        self._nonces.extend(nonces)

    def seen(self, nonce: bytes) -> bool:
        return nonce in self._nonces

    def accept(self, ctr: int, nonce: bytes):
        """Record an accepted report. Returns only once it is on disk."""
        nonces = deque(self._nonces, maxlen=NONCE_HISTORY)
        nonces.append(nonce)
        tmp = self.path + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump({"last_ctr": ctr, "nonces": [n.hex() for n in nonces]}, f)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, self.path)
        dir_fd = os.open(os.path.dirname(self.path), os.O_RDONLY)
        try:
            os.fsync(dir_fd)
        finally:
            os.close(dir_fd)
        self.last_ctr, self._nonces = ctr, nonces

    def close(self):
        self._lock.close()
