# Hardware

| Part | Connection |
|---|---|
| MPU-6500 | SPI1: SCK P0_23, MOSI P0_21, MISO P0_22, SS0 P0_20, 3V3, GND |
| AHT21B | SCL P0_30, SDA P0_31, 3V3, GND |
| Coin vibration motor module | Control P1_6, powered from USB 5 V, common ground with the board |
| DC motor | Two 18650 cells in parallel, its own supply |

**Never fit 3V3 pull-ups before flashing this firmware.** Firmware that leaves these pins in the 1.8 V domain would be damaged by them.

## Recommended to reduce motor noise (not all fitted or tested here)

- 100 nF ceramic capacitors at the DC motor terminals, and a flyback diode (1N5819 or 1N4007).
- 10 uF and 100 nF across the MPU-6500 supply pins.
- Short sensor wires, routed away from the motor wires.
- A fuse on the 18650 battery lead.
