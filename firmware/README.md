# ESP32-CAM firmware

1. Copy `config.h.example` to `config.h`.
2. Fill in Wi-Fi credentials, gate device key, gate URL, and gate type.
3. Set the actual GPIOs in `pins.h` after checking the AI Thinker ESP32-CAM pinout.
4. Install ESP32 board support plus ESP32QRCodeReader, ArduinoJson, LiquidCrystal_I2C, and ESP32Servo.
5. Select the AI Thinker ESP32-CAM board with PSRAM and compile.

The QR decoder runs on a FreeRTOS task. The main loop sends `{gate, qr}` to `gateScan` with `X-Device-Key`. The barrier is opened only after a successful `{ok:true, open:true}` response. Failed/offline requests remain closed.

For a production HTTPS endpoint, configure `GATE_ROOT_CA_CERT` with the trusted root CA PEM. TLS verification is not disabled. GPIOs and sensor polarity are bench tasks, not inferred defaults.
