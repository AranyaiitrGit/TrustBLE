# TinyML

Logistic regression on the vibration level in 7 frequency bands (4-500 Hz), with the median of the last 5 windows taken on the board.

| File | Content |
|---|---|
| `data/recording_2026-12-30.npz` | 160 windows of 256 samples x 3 axes (mg), with round number and fault on/off |
| `train.py` | Trains, tests on unseen rounds, writes `../firmware/dsp/ml_model.h` |
| `record.py` | Records new data from the board over SWD |

```bash
python3 train.py
```

Rebuild and flash the firmware after training.

| Unseen rounds (no smoothing) | Faults found | False alarms |
|---|---|---|
| Model | 80/80 | 1/80 |
| Single 90-200 Hz cut-off | 80/80 | 3/80 |

The model knows one setup and one kind of fault. Record and retrain for any other. `record.py` was tidied for this repository and has not been run on hardware in this form.
