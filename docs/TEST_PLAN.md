# TrustBLE test plan

## Rules
- Run the stages in order. Do not start a stage until the one before it passes.
- Change one thing at a time. If a stage fails, fix that and repeat the same stage.
- No firmware or threshold changes during a stage.
- Record every run in `test_log.md`: date, stage, setup, numbers, pass or fail.
- If hardware is moved, restart from stage 3.

## Stages

| # | Objective | You | Claude | Pass mark |
|---|---|---|---|---|
| 0 | Fix the setup | Charge and measure the DC motor battery; clamp the DC motor; mount the coin motor beside the MPU-6500; photograph it | Back up the current firmware image; start the log | Voltage and photo recorded; nothing loose |
| 1 | Sensors are healthy | Both motors off | Read 2 minutes of reports and SPI timeout count | No SPI timeouts, no SENSOR_FAULT, all NORMAL |
| 2 | FFT is correct | Nothing | Feed known 50, 100 and 150 Hz sine waves to the on-board FFT; time the sampling window | Peak within 1 bin, amplitude within 10%, sample rate within 5% |
| 3 | Coin motor signal | Switch coin motor off/on 3 times, DC motor off | Record total and 90-200 Hz band values | Every "on" clearly above every "off" |
| 4 | DC motor is stable | Run DC motor only for 5 minutes | Record vibration, temperature, timeouts, report rate | Vibration within +/-20% of its median; at least 3 windows/s; no gap over 5 s; at most 1 SENSOR_FAULT per 100 reports |
| 5 | Enough margin (go / no-go) | DC motor on; coin motor off/on 3 times | Compare band values | Band with coin on is at least 5 times band with coin off |
| 6 | Detection works | DC motor on, press BUTTON2, then 5 rounds of 30 s off and 30 s on | Count results | All 5 faults detected; at most 1 false alarm per 100 reports |
| 7 | Detection repeats | Repeat stage 6 after 10 minutes running, then after a power cycle (press BUTTON2 again) | Count results | Same pass mark as stage 6 |
| 8 | Security works | Power cycle when asked | Send good, tampered and replayed reports | Good accepted; others rejected, including replays after the power cycle |

## If stage 5 fails
Move the coin motor closer or stiffen the mounting and repeat stage 5. If it still fails, change the detection method (compare the whole spectrum, or TinyML) before going on.

## After stage 8
Energy measurement, then TinyML, each with its own objective and pass mark.
