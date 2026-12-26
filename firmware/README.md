# ESP32-CAM gate firmware

Two AI-Thinker-style ESP32-CAM units use this same sketch:
- GATE 01: copy `config.entry.example.h` to `config.h`; set `GATE_TYPE` to `entry`.
- GATE 02: copy `config.exit.example.h` to `config.h`; set `GATE_TYPE` to `exit`.

Both boards join the same router as the laptop. The QR reader decodes the raw
QR payload and accepts only exactly 24 alphanumeric characters. The main loop
sends `{ "gate": "entry"|"exit", "qr": "<24 chars>" }` to the existing
Firebase Functions Emulator `gateScan` HTTP endpoint using the
`X-Device-Key` header. The PC/Firebase backend remains authoritative for QR
expiry/use, identity, slot assignment/release and visit records.

The barrier stays closed unless the HTTP response is 2xx and contains both
`ok: true` and `open: true`. The LCD displays the returned slot/message.
The IR sensor must report beam-break then beam-clear; a 10-second fallback
closes the barrier if passage detection does not complete.

## Build settings

- Arduino IDE: AI Thinker ESP32-CAM
- PSRAM: Enabled
- Serial Monitor: 115200 baud
- Libraries: ESP32QRCodeReader (Alvaro Viebrantz), ArduinoJson, ESP32Servo,
  LiquidCrystal_I2C
- QR reader setup failure (e.g. missing PSRAM/camera init) halts the gate.

## Pin and module assumptions

See `pins.h` and `../docs/esp32-docker-integration.md`.
The current proposed wiring uses I2C on GPIO13/14, LCD address 0x27,
PCF8574-compatible expander address 0x26, servo PWM on GPIO2 and buzzer
transistor control on GPIO4. PCF8574 P0 is the IR input and P2 is an
active-low status LED output. GPIO13/14 overlap the microSD interface.
GPIO2 is a boot strap pin; GPIO4 also controls the onboard flash LED.
Do not connect the SD card. Disconnect the servo signal during flashing and
check it does not pull GPIO2 HIGH during reset.

Power the SG90 from a separate regulated 5V supply, with a common ground to
the ESP32-CAM. Do not power the servo from 3V3. Check I2C pull-ups: ESP32 GPIO
is not 5V tolerant. Use level shifting or verified 3.3V pull-ups. Confirm the
PCF8574 IC marking, I2C addresses, IR output voltage and active polarity before
connecting the modules.

## Network

Replace `192.168.1.20` in each gate config with the laptop's current LAN IPv4
address. Never use `localhost` in ESP32 configuration. Docker must publish
port 5001 to the LAN and Windows Firewall must allow TCP 5001 on the Private
profile. Use a trusted private network only; HTTP device-key traffic is not
encrypted and must not be port-forwarded to the public internet.

Full steps: `../docs/esp32-docker-integration.md`.
