> Raw log files and firmware backups named below are not part of this repository.

# TrustBLE test log

## Stage 0: fix the setup (2026-12-29, in progress)
- Firmware backup: `backups/stage0_2026-12-29.hex` and `.elf` (copy of the last build)
- Check that the backup matches the board: verified, 188256 bytes
- Board sending reports over serial: yes, about 1 per second, class NORMAL, rms 18 mg
- DC motor battery: two 18650 cells in parallel, 3.5 V (low, needs charging)
- DC motor clamped: done (reported by user)
- Coin motor mounted 4 cm from MPU-6500: done (reported by user)
- Photos: test_photos/stage0_top.jpg, stage0_side.jpg
- Seen in photos: DC motor taped over the MPU-6500; yellow piece on the motor shaft; 5 V fan on the same board
- Result: not yet passed (charge cells, secure motor, check shaft piece)
- Decision (user): continue with this setup as a mimic of an industrial environment; changes come later

## Stage 1: sensors healthy, motors off (2026-12-29)
- Received over Bluetooth for 120 s (log: stage1_ble.log): 121 reports {'NORMAL': 121} median 15 min 14 max 15 flags {"['WATCHDOG_RESET']": 121}
- SPI timeouts: 0
- USB serial output stalled; firmware kept reporting (cause not found)
- WATCHDOG_RESET flag set on reports; most likely from the firmware check in stage 0
- Result: PASS

## Stage 2: FFT correct (2026-12-29)
Temporary test firmware, synthetic sine waves; current firmware restored and verified afterwards.

| Input (amplitude, peak) | Peak found | RMS (expected) | 90-200 Hz band (expected) |
|---|---|---|---|
| 50 Hz, 200 mg | 50.8 Hz | 141.5 (141.4) | 0.2 (0) |
| 100 Hz, 200 mg | 101.6 Hz | 141.2 (141.4) | 141.1 (141.4) |
| 150 Hz, 200 mg | 148.4 Hz | 141.5 (141.4) | 141.5 (141.4) |
| 50 Hz 200 mg + 150 Hz 100 mg | 50.8 Hz | 158.0 (158.1) | 70.8 (70.7) |

- Sample rate: 999.5 Hz (235 windows in 60.19 s, PC clock)
- Result: PASS
- The learned baseline was cleared by the reflash; it is relearned in stage 6

## Stage 3: coin motor signal (2026-12-29)
DC motor and fan off (confirmed by user). Coin motor switched from the PC. 10 windows per state, median, read from board RAM.

| Round | Off: total / band | On: total / band | Peak when on |
|---|---|---|---|
| 1 | 5 / 3 mg | 307 / 307 mg | 184 Hz |
| 2 | 5 / 3 mg | 316 / 315 mg | 184 Hz |
| 3 | 5 / 3 mg | 312 / 311 mg | 184 Hz |

- Note: rest level in stage 1 was 14-15 mg with a steady 164 Hz peak; possibly the fan was running then
- Result: PASS

## Stage 4: DC motor stable for 5 minutes (2026-12-29)
Cells reported charged (voltage not given). Coin motor and fan off. Log: stage4_ble.log.

| Check | Result | Pass mark |
|---|---|---|
| Reports | 301, no gaps over 1.3 s, none missed | no gap over 5 s |
| SENSOR_FAULT | 7 (2.3 per 100), 9 SPI timeouts | at most 1 per 100 |
| Total vibration | median 291 mg, 176-817; 31 reports outside +/-20% | all within +/-20% |
| Last minute | 247-281 mg (3 faults) | |
| 90-200 Hz band | median 30 mg (9-353, 25 samples) | used in stage 5 |
| Temperature | 24.2 to 39.3 C, still rising | |

- Result: FAIL (sensor faults, vibration spread)

## Stage 3 repeat: MPU-6500 moved away from DC motor (2026-12-29)
Photo: test_photos/stage3b_moved.jpg. DC motor and fan off.

| Round | Off: total / band | On: total / band | Peak when on |
|---|---|---|---|
| 1 | 5 / 3 mg | 292 / 292 mg | 188 Hz |
| 2 | 5 / 3 mg | 291 / 291 mg | 188 Hz |
| 3 | 5 / 3 mg | 290 / 290 mg | 188 Hz |

- Result: PASS

## Stage 4 retest after moving the MPU-6500 away (2026-12-29)
Cell voltage not given. Coin motor and fan off. Log: stage4_run2.log.

| Check | Run 1 | Retest |
|---|---|---|
| SENSOR_FAULT / SPI timeouts (301 reports) | 7 / 9 | 11 / 13 |
| Total vibration, median (range) | 291 (176-817) mg | 796 (306-1325) mg |
| Reports outside +/-20% | 31 | 48 |
| 90-200 Hz band, median (range) | 30 (9-353) mg | 358 (14-668) mg |
| Temperature | 24.2 to 39.3 C | 24.7 to 32.8 C |
| Result | FAIL | FAIL |

- Total by minute (retest): 884, 880, 814, 714, 630 mg
- Retest band level is above the coin motor's 291 mg, so stage 5 cannot pass as mounted
- Yellow piece still on the DC motor shaft (photo); next change to try: remove it

## Stage 4, third run: yellow piece removed from shaft (2026-12-29)
Coin motor and fan off. Log: stage4_run3.log.

- SENSOR_FAULT 17 of 301, SPI timeouts 24
- Total vibration median 792 mg (142-1184), 109 reports outside +/-20%, last minute median 1018
- 90-200 Hz band median 159 mg (17-262); coin motor alone is 291 mg
- Temperature 32.4 to 44.2 C
- Result: FAIL. Removing the yellow piece did not fix it
- Faults over the three runs: 7, 11, 17; none in stage 1 with motors off

## Stage 5/6 with TinyML model (2026-12-30), setup unchanged
- Recording: DC motor on, coin motor off/on, 5 rounds, 160 windows (tinyml/data_2026-12-30_raw.pkl)
- Model: logistic regression on 7 FFT band levels, median of last 5 windows (tinyml/train2.py, firmware/dsp/ml_model.h)
- Unseen-round test on the PC: 80/80 faults, 1/80 false (simple 90-200 Hz cut-off: 80/80, 3/80)
- On the board, live over Bluetooth, 3 rounds of 20 s (first 4 s after each switch not counted):
  coin off 48 reports, 0 alarms; coin on 48 reports, 47 alarms, 1 SENSOR_FAULT; attack tests PASS
- First live attempt received 0 reports (firmware was running; a retry connected)
- Temperature reached 45.9 C
- Not yet tested: after cooling/restart, another day
- Previous fft_features.c: backups/before_ml/
