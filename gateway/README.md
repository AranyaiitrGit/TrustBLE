# Gateway

| File | Purpose |
|---|---|
| `receiver_ble.py` | Receives reports over BLE with `gatttool`, verifies them, then runs attack self-tests |
| `receiver.py` | Verification logic; can also read reports from the USB serial port |
| `replay_state.py` | Saves the last counter and random numbers to disk |

```bash
python3 receiver_ble.py --addr XX:XX:XX:XX:XX:XX --duration 30
```

A report is accepted only if its length and tag are correct, its counter is newer, its random number is unseen and the new state is saved.

The attack self-tests build replayed, altered and forged messages on the PC from a captured report; they are not sent over the air.

`gateway_state.json` is created on first use. Deleting it, or using a new one, allows an old report to be accepted until a newer one arrives.
