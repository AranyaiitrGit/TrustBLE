# Motor noise test

Diagnostic firmware with sensors only (no BLE, no signing). It prints one line per second on the USB serial port (115200), for comparing behaviour with a motor off and on. BUTTON1 switches the coin motor.

```bash
make MAXIM_PATH=$HOME/MaximSDK
```

```bash
make MAXIM_PATH=$HOME/MaximSDK flash.openocd
```

Flashing this replaces the main firmware.
