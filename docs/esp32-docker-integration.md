# ESP32-CAM ↔ Docker/Firebase gate integration

## Architecture

- Entry and Exit ESP32-CAM boards join the same trusted Wi-Fi router as the laptop.
- Each board scans a QR and decodes its raw 24-character alphanumeric token.
- Each board POSTs { "gate": "entry"|"exit", "qr": "<24 chars>" } to the existing
  Firebase Functions Emulator endpoint:
  http://<LAPTOP_LAN_IP>:5001/smart-parking-demo/asia-south1/gateScan
- The endpoint checks the per-gate device key, then performs the existing
  Firestore transaction. The PC/backend remains authoritative for QR validity,
  token use/expiry, slot allocation/release, owner status and visit records.
- The ESP32 opens its barrier only when HTTP is 2xx and JSON has both ok=true
  and open=true. It displays the returned slot/message. Network, parse,
  authentication and backend failures are fail-closed.

## LAN setup (Windows)

1. Connect the laptop and both ESP32-CAM boards to the same private Wi-Fi router.
2. Run ipconfig and note the laptop's Wi-Fi IPv4 address, e.g. 192.168.1.20.
   Do not use localhost or 127.0.0.1 in ESP32 config.h.
3. Copy .env.docker.example to .env and generate unique Entry/Exit keys:
   python -c "import secrets; print(secrets.token_urlsafe(32))"
   Set ENTRY_GATE_DEVICE_KEY and EXIT_GATE_DEVICE_KEY in .env.
4. In each gate's config example, set router SSID/password, laptop IPv4, and
   the matching per-gate key. Copy the selected example to firmware/config.h
   before compiling that board.
5. Start/recreate Docker after changing .env:
   docker compose up --build -d
6. Allow TCP ports 5000, 5001, 8080, 8081, and 9099 on Windows Defender Firewall
   for the Private profile only. Do not expose these emulator ports to Public
   Wi-Fi or forward them on the router. Emulator UI port 4000 remains loopback-only.
7. Optional Windows Firewall rule (run PowerShell as Administrator). This opens
   only the required application/emulator ports on the Private profile:
   New-NetFirewallRule -DisplayName "Smart Parking LAN" -Direction Inbound -Action Allow -Protocol TCP -LocalPort 5000,5001,8080,8081,9099 -Profile Private
8. Check the Emulator UI locally:
   http://localhost:4000
   Check the employee app from a phone:
   http://<LAPTOP_LAN_IP>:8081
   Visitor Hosting:
   http://<LAPTOP_LAN_IP>:5000

## Device credentials

The backend accepts ENTRY_GATE_DEVICE_KEY for gate=entry and EXIT_GATE_DEVICE_KEY
for gate=exit. GATE_DEVICE_KEY remains as a backward-compatible shared-key
fallback for the current browser simulator/older local setup. Prefer distinct
keys for physical devices. Do not commit .env or firmware/config.h.

## Arduino firmware

The shared sketch is firmware/smart_parking.ino. Build it twice:
- Entry board: firmware/config.h copied from config.entry.example.h
- Exit board: firmware/config.h copied from config.exit.example.h

Select AI Thinker ESP32-CAM with PSRAM enabled. Required libraries:
ESP32QRCodeReader, ArduinoJson, ESP32Servo, and LiquidCrystal_I2C.

The QR reader's QRCodeData has payloadLen; firmware validates exactly 24 bytes
using that length instead of assuming NUL termination. Camera setup failure
stops scanning. It uses the existing QR library camera reader; do not add a
second esp_camera_fb_get() loop.

## Peripheral assumptions to verify

The current mapping is a proposal based on the project list/photo.

The ESP32QRCodeReader library requires PSRAM and documents testing with OV2640.
The project component list mentions OV5640; confirm the actual camera sensor PID.
If the installed module is OV5640, camera/decoder compatibility remains unverified
until the QR scanner is tested on that exact module.
- GPIO13 SDA, GPIO14 SCL; these are microSD pins on AI Thinker ESP32-CAM.
  Do not use the microSD socket at the same time.
- PCF8574-compatible I2C expander 0x26; P0 = IR input and P2 = active-low
  status LED. GPIO4 drives the BC547B buzzer transistor through a base resistor;
  GPIO4 also controls the onboard flash LED, so it may blink during beeps.
- 16x2 LCD backpack at 0x27.
- GPIO2 = SG90 signal. GPIO2 is a strapping pin; disconnect servo signal while
  flashing and ensure the servo driver does not force it HIGH at reset.
- Use a separate regulated 5V supply for servo(s), with common ground to ESP32.
  Do not power an SG90 from the ESP32 3V3 pin.
- PCF8574/LCD breakout pull-ups may go to 5V. ESP32 GPIO is not 5V tolerant:
  use a bidirectional I2C level shifter or verified 3.3V pull-ups.
- Verify the exact expander IC marking, LCD address, IR output polarity and
  IR output voltage before connecting. The photo cannot prove these details.

## Bench bring-up

1. With motors disconnected, flash Entry and Exit separately and confirm each
   reports camera setup success, I2C devices at 0x26/0x27, and Wi-Fi IP.
2. Test the Functions endpoint from the laptop using a fresh valid QR token
   with X-Device-Key for the matching gate.
3. Test an invalid token; confirm the ESP32 displays denial and leaves servo closed.
4. Test a fresh entry QR; confirm Firestore assigns a slot and the Entry LCD
   shows that slot.
5. Test a fresh exit QR; confirm Firestore releases the slot.
6. Connect servo only after supply, pin and safe angle checks. Test IR beam-break
   then beam-clear closure, and the 10-second fallback.

HTTP device-key traffic is plaintext on the LAN. Use only a trusted private
network for this local demo; never port-forward the emulator or expose it publicly.
