# TrustBLE

**A machine monitor you don't have to take on trust:** on-device TinyML and signed Bluetooth LE reports on the MAX32655FTHR.

> **Proof of concept and hobby project. Not ready for real deployment.**

![Bench setup](docs/images/setup.jpg)

## What it does

```mermaid
flowchart LR
    V["MPU-6500<br/>vibration"] --> F["FFT"] --> ML["TinyML model"] --> S["AES-CMAC<br/>signed report"]
    T["AHT21B<br/>temperature"] --> S
    S -- "BLE (untrusted)" --> G["Gateway: verify,<br/>then accept or reject"]
```

- Decides on the microcontroller whether vibration is abnormal.
- Signs every report; the gateway rejects altered, forged and replayed ones.
- Reports `SENSOR_FAULT`, not `NORMAL`, when it has no trustworthy vibration data.

## Results (bench, one session)

| Test | Result |
|---|---|
| Fault on, live | 47 anomaly alarms in 48 reports (the other was a sensor fault) |
| Fault off, live | 0 alarms in 48 reports |
| Replayed, altered, forged reports | Rejected |

The first 4 seconds after each switch were not counted. The model has not been retested after a restart or on another day, and the 5-minute DC motor stability test did not pass. See [the report](docs/REPORT.md).

## Folders

| Folder | Content |
|---|---|
| [firmware/](firmware/README.md) | Node firmware |
| [gateway/](gateway/README.md) | PC gateway |
| [tinyml/](tinyml/README.md) | Training data and scripts |
| [tests/](tests/README.md) | Host tests |
| [motor_noise_test/](motor_noise_test/README.md) | Sensor-only diagnostic firmware |
| [docs/](docs/README.md) | Report, hardware, test plan and log |

## Quick start

You need the [Analog Devices MSDK](https://github.com/analogdevicesinc/msdk), Linux with BlueZ (`gatttool`), and Python 3.

```bash
pip install -r requirements.txt
```

```bash
make -C firmware MAXIM_PATH=$HOME/MaximSDK BOARD=FTHR_Apps_P1
```

```bash
make -C firmware MAXIM_PATH=$HOME/MaximSDK BOARD=FTHR_Apps_P1 flash.openocd
```

```bash
python3 gateway/receiver_ble.py --addr XX:XX:XX:XX:XX:XX --duration 30
```

The ARM compiler and OpenOCD from the MSDK must be on your `PATH`.

## Security warning

The key in `firmware/main.c` and `gateway/receiver.py` is a **public demo key**. Replace it before any use. Reports are signed, **not encrypted**.

## Feedback and thanks

All feedback and comments are welcome. Thank you to everyone who has helped with this project.

# Documents

- [REPORT.md](REPORT.md): final report
- [HARDWARE.md](HARDWARE.md): wiring
- [TEST_PLAN.md](TEST_PLAN.md): test stages
- [TEST_LOG.md](TEST_LOG.md): what was run and measured
