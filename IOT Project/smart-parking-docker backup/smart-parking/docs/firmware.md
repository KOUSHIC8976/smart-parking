# ESP32-CAM firmware notes

## Libraries and reader API

The sketch uses the `ESP32QRCodeReader` library with `CAMERA_MODEL_AI_THINKER`. Its upstream example constructs `ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER)`, calls `reader.setup()` and `reader.beginOnCore(1)`, and reads a `QRCodeData` structure through `receiveQrCode`. The decoded payload is available through `qrCodeData.payload` when `qrCodeData.valid` is true. The upstream project notes that the QR reader requires PSRAM and a compatible camera module.

Reference: [ESP32QRCodeReader upstream repository](https://github.com/alvarowolfx/ESP32QRCodeReader).

## Hardware placeholders

The sketch has functions for:

- `openBarrier()`
- `closeBarrier()`
- `showLCD()`
- `beep()`
- `vehiclePassed()`

Actual GPIO assignments are in `pins.h`. Keep the pin definitions at `-1` until the team has checked the AI Thinker ESP32-CAM pinout. Several pins are used by the camera and must not be reused.

The vehicle sensor is assumed active LOW when wired. If no sensor pin is assigned, the firmware closes the barrier after ten seconds.

## Safety behavior

The barrier starts closed. A QR token is never enough by itself to open the barrier: the firmware must receive a successful cloud reply with both `ok: true` and `open: true`. HTTP timeout, malformed reply, offline Wi-Fi, invalid device key, invalid TLS certificate, or denied QR keeps the barrier closed. HTTPS uses CA validation; the project deliberately does not disable certificate checks.

## Before connecting a real barrier

1. Compile the sketch with the selected board and installed libraries.
2. Verify camera QR decoding with the supplied test tools.
3. Test the HTTP request against the local gate simulator / Functions emulator.
4. Test servo movement without a vehicle in the lane.
5. Verify sensor polarity and the ten-second fail-safe timeout.
6. Only then connect the actual barrier mechanism.
