# TrustBLE: a machine monitor you don't have to take on trust

**Zero-trust, on-device AI for predictive maintenance on the MAX32655FTHR**
Final report, 30 December 2026 (proof of concept)

---

## 1. The problem

A maintenance system acts on what its sensors report. If nobody can check where a report came from, the system can be misled:

- a recorded **"healthy"** message is replayed while the machine is failing;
- a value is **altered** on the way;
- a **fake alarm** stops a production line for nothing.

Many low-cost and legacy sensor links carry no message authentication (classic Modbus is a well-known example). Secure industrial protocols exist, but they are often not used at the small sensor node.

```mermaid
flowchart LR
    M["Failing machine"] --> S["Sensor node"]
    S -- "unprotected link" --> G["Monitoring PC"]
    A["Attacker nearby"] -. "replay / alter / forge" .-> G
    G --> D["Wrong decision:<br/>breakdown or needless stop"]
```

## 2. Our solution

TrustBLE does two things on one small microcontroller:

1. **Decides at the machine** whether the vibration is abnormal, using a TinyML model.
2. **Proves every report**, so the gateway accepts it only if it is genuine, unaltered and new.

```mermaid
flowchart LR
    subgraph NODE["MAX32655 sensor node"]
        direction LR
        V["MPU-6500<br/>vibration"] --> F["FFT"] --> ML["TinyML<br/>model"] --> P["Report"]
        T["AHT21B<br/>temperature"] --> P
        R["Hardware random<br/>number"] --> P
        C["Counter saved<br/>in flash"] --> P
        P --> MAC["AES-CMAC<br/>signature"]
    end
    MAC -- "Bluetooth LE<br/>(treated as untrusted)" --> GW["Gateway<br/>verifies first"]
    GW --> OK["Accept and show"]
    GW --> NO["Reject with reason"]
```

## 3. What is new here

| Contribution | Why it matters |
|---|---|
| **Security at the sensor itself** | Each report is signed before it leaves the chip, so protection does not depend on the radio link |
| **Zero-trust gateway** | Nothing is shown as genuine until signature, counter and random number pass |
| **Replay protection that survives restarts** | Counter kept in flash on the node and on disk at the gateway |
| **AI and security on the same chip** | No cloud and no extra security processor |
| **Fails visibly** | If the vibration sensor has no trustworthy data, the node reports `SENSOR_FAULT`, never `NORMAL` |
| **Learns the machine** | The model is trained on recordings from the machine it watches |

### Compared with an unprotected sensor link

| | Unprotected link | TrustBLE |
|---|---|---|
| Altered value | Accepted | Rejected |
| Message from a device without the key | Accepted | Rejected |
| Old message sent again | Accepted | Rejected |
| Where the decision is made | Usually on a server | On the node |

This compares with a link that has no protection, not with every industrial product.

## 4. Security design

### 4.1 What one report contains

```mermaid
flowchart LR
    A["Counter<br/>4 bytes"] --- B["Random number<br/>8 bytes"] --- C["Status, temperature,<br/>vibration, confidence,<br/>frequency, flags<br/>8 bytes"] --- D["AES-CMAC tag<br/>16 bytes"]
```

The tag covers the first 20 bytes. A report is 36 bytes in total.

### 4.2 How the gateway decides

```mermaid
flowchart TD
    IN["Report received"] --> L{"Correct length?"}
    L -- no --> X["REJECT"]
    L -- yes --> M{"Signature matches?"}
    M -- no --> X
    M -- yes --> C{"Counter newer than<br/>the last accepted?"}
    C -- no --> X
    C -- yes --> N{"Random number<br/>never seen?"}
    N -- no --> X
    N -- yes --> S{"Saved to disk?"}
    S -- no --> X
    S -- yes --> OK["ACCEPT"]
```

### 4.3 Attacks tried

```mermaid
sequenceDiagram
    participant Node
    participant Gateway
    participant Attacker
    Node->>Gateway: genuine signed report
    Gateway-->>Node: accepted
    Attacker->>Gateway: same report again
    Gateway-->>Attacker: rejected (old counter)
    Attacker->>Gateway: one value changed
    Gateway-->>Attacker: rejected (signature)
    Attacker->>Gateway: new report, wrong key
    Gateway-->>Attacker: rejected (signature)
```

The attack messages were built from a captured genuine report and fed to the gateway's checking code on the PC. They were not sent over the air by a second radio.

### 4.4 What it does not protect against

- **Reading the data:** reports are signed, not encrypted.
- **Stolen key:** the demo key is in the source code and is the same for gateway and node. Someone with access to the board's debug port could take it.
- **Jamming:** blocked reports are not prevented. The gateway does not yet raise an alarm for missing ones.
- **More than one node:** reports carry no device ID, so each node would need its own key and state.

## 5. Edge AI

```mermaid
flowchart TD
    A["256 samples per axis<br/>at 1000 samples/s"] --> B["FFT, three axes combined"]
    B --> C["Level in 7 frequency bands<br/>4 to 500 Hz"]
    C --> D{"Total below 50 mg?"}
    D -- yes --> N["NORMAL"]
    D -- no --> E["Logistic regression score,<br/>median of last 5 windows"]
    E --> F{"Score above 0?"}
    F -- no --> N
    F -- yes --> G["ANOMALY"]
```

How the model was made:

```mermaid
flowchart LR
    R["Record on the board:<br/>DC motor, fault off and on"] --> T["Train on the PC"] --> U["Test on rounds<br/>not used in training"] --> H["Export weights<br/>to a C header"] --> B["Flash and test live"]
```

Only the 36-byte signed result is sent, about once a second. Sending raw three-axis data would need about 6000 bytes a second (calculated, not measured).

The anomaly is reported with the code `BEARING`. It is not a real bearing diagnosis.

## 6. Demonstrator

| Part | Role | Connection |
|---|---|---|
| MAX32655FTHR (Cortex-M4F) | Processing, AES, random numbers, BLE | USB to PC |
| MPU-6500 | 3-axis vibration | SPI1: SCK P0_23, MOSI P0_21, MISO P0_22, SS0 P0_20 |
| AHT21B | Temperature | I2C (software): SCL P0_30, SDA P0_31 |
| 5 V DC motor | The monitored "machine" | Two 18650 cells in parallel, separate supply |
| Coin vibration motor | Injects the "fault" | Control P1_6, powered from USB, common ground |

A 5 V fan on the same board was kept off in the later tests. 

![Bench setup](images/setup.jpg)

## 7. Results

### 7.1 Fault detection, live on the board

| Fault injector | Reports | Anomaly alarms |
|---|---|---|
| Off (DC motor only) | 48 | **0** |
| On | 48 | **47** (the other was a sensor fault) |

Three off/on rounds. The first 4 seconds after each switch were not counted.

### 7.2 Model on unseen recordings (PC)

| Method | Faults found | False alarms |
|---|---|---|
| TinyML model | 80 of 80 | 1 of 80 |
| Simple 90-200 Hz cut-off | 80 of 80 | 3 of 80 |

### 7.3 Security

| Test | Result |
|---|---|
| Replay, altered value, wrong key | All rejected |
| Gateway replay-protection tests, including restarts | 8 of 8 passed |
| Node counter storage, simulated with 20,000 power cuts | Passed |

The counter test is a simulation on the PC. A real power cycle of the board has not been tested.

### 7.4 Component tests

| Test | Result |
|---|---|
| Sensors, motors off, 2 minutes | Passed: 121 reports, no faults |
| FFT with 50, 100 and 150 Hz signals | Passed; sample rate 999.5 Hz |
| Fault motor alone, 3 rounds | Passed: about 291 mg on, 5 mg off |
| DC motor alone, 5 minutes, 3 runs | **Not passed:** 7, 11 and 17 sensor faults in 301 reports; vibration not steady |

## 8. Engineering problems solved

| Problem | Solution |
|---|---|
| Board stalled on SPI when the DC motor ran | SPI timeout with automatic restart of the bus, plus capacitors and a separate motor supply |
| Chip has no DWT cycle counter | Timing moved to hardware timer TMR3 |
| Fixed cut-offs failed when the motor's vibration changed | Model trained on recordings from this setup |
| A restart could repeat old counter values | Counter saved in flash in reserved blocks |

## 9. Real-world use

Possible uses are pumps, fans, conveyor motors and compressors, especially where the radio link cannot be trusted and a false report is costly. These are intended uses; only the bench demonstrator has been tested.

## 10. Limitations

- Trained and tested on one setup in one session; not yet repeated after a restart or on another day.
- One kind of fault only.
- Occasional sensor faults remain with the DC motor running.
- Temperature readings reached about 46 C in long runs.
- Energy use has not been measured.
- See section 4.4 for security limits.

## 11. Roadmap

```mermaid
flowchart LR
    A["Retest after restart<br/>and on other days"] --> B["Unique key per device<br/>and secure storage"] --> C["Encryption and<br/>device ID"] --> D["More fault types"] --> E["Energy measurement<br/>and battery operation"]
```

## 12. Files

| Path | Content |
|---|---|
| `firmware/` | Firmware for the board |
| `gateway/` | Gateway and checks |
| `tests/` | Security tests |
| `tinyml/` | Training data and scripts |
| `docs/TEST_PLAN.md`, `docs/TEST_LOG.md` | Test stages and results |

---

## A note on scope

This is a **proof of concept and a hobby project**. It is not ready for real deployment. Anyone who wants to use these ideas in practice must carefully consider all the factors, including safety, security and key management, reliability, electrical noise, mounting, environmental conditions, power, and the relevant standards and regulations.

## Feedback and thanks

All feedback and comments are welcome.

Thank you to everyone who has helped with this project.
