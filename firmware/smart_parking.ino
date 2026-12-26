#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <ctype.h>
#include <string.h>
#include <ESP32QRCodeReader.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#include "config.h"
#include "pins.h"

#if !defined(WIFI_SSID) || !defined(WIFI_PASSWORD) || !defined(GATE_DEVICE_KEY)
#error "Copy config.h.example to config.h and configure Wi-Fi/device key."
#endif
#if !defined(GATE_TYPE)
#error "Set GATE_TYPE to entry or exit."
#endif
#if !defined(GATE_SCAN_URL)
#error "Set GATE_SCAN_URL to the laptop's LAN-reachable Functions emulator URL."
#endif

ESP32QRCodeReader qrReader(CAMERA_MODEL_AI_THINKER);
LiquidCrystal_I2C lcd(LCD_I2C_ADDRESS, LCD_COLUMNS, LCD_ROWS);
Servo gateServo;
QueueHandle_t qrQueue = nullptr;

struct GateReply {
  bool ok;
  bool open;
  String slot;
  String message;
};

enum GateState { Idle, WaitingCloud, WaitingForVehicle, Closing };
GateState gateState = Idle;

bool cameraReady = false;
bool servoReady = false;
bool expanderReady = false;
bool wifiWasConnected = false;

uint8_t pcfOutputLatch = (1U << PCF_IR_BIT) | (1U << PCF_STATUS_LED_BIT); // IR released HIGH; active-low LED off
bool vehicleBeamBroken = false;
bool stableBeamBroken = false;
bool lastRawBeamBroken = false;
unsigned long beamChangedAt = 0;
unsigned long vehicleOpenedAt = 0;
unsigned long wifiRetryAt = 0;
uint8_t wifiRetryIndex = 0;

const uint32_t wifiRetryMs[] = {1000, 2000, 4000, 8000, 16000, 30000};

bool writeExpander() {
  if (!expanderReady) return false;
  Wire.beginTransmission(PCF8574_ADDRESS);
  Wire.write(pcfOutputLatch);
  const uint8_t error = Wire.endTransmission();
  if (error != 0) {
    expanderReady = false;
    Serial.printf("PCF8574 write failed, I2C error=%u\n", error);
    return false;
  }
  return true;
}

bool setExpanderBit(uint8_t bit, bool high) {
  if (bit > 7 || !expanderReady) return false;
  if (high) pcfOutputLatch |= (1U << bit);
  else pcfOutputLatch &= ~(1U << bit);
  return writeExpander();
}

bool setStatusLed(bool on) {
#if STATUS_LED_ACTIVE_LOW
  return setExpanderBit(PCF_STATUS_LED_BIT, !on);
#else
  return setExpanderBit(PCF_STATUS_LED_BIT, on);
#endif
}

bool readVehicleSensor(bool &beamBroken) {
  if (!expanderReady) return false;

  // Keep the PCF8574 quasi-bidirectional input released HIGH before reading.
  pcfOutputLatch |= (1U << PCF_IR_BIT);
  if (!writeExpander()) return false;

  Wire.requestFrom((uint8_t)PCF8574_ADDRESS, (uint8_t)1);
  if (Wire.available() < 1) {
    Serial.println("PCF8574 read failed");
    expanderReady = false;
    return false;
  }
  const uint8_t portValue = Wire.read();
#if VEHICLE_SENSOR_ACTIVE_LOW
  beamBroken = (portValue & (1U << PCF_IR_BIT)) == 0;
#else
  beamBroken = (portValue & (1U << PCF_IR_BIT)) != 0;
#endif
  return true;
}

bool i2cDevicePresent(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

void showLCD(const String &line1, const String &line2) {
  Serial.printf("LCD: %-16s | %-16s\n", line1.c_str(), line2.c_str());
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1.substring(0, LCD_COLUMNS));
  lcd.setCursor(0, 1);
  lcd.print(line2.substring(0, LCD_COLUMNS));
}

void beep(unsigned int count = 1, unsigned int onMs = 90, unsigned int offMs = 80) {
#if BUZZER_PIN >= 0
  for (unsigned int i = 0; i < count; ++i) {
    tone(BUZZER_PIN, 1800, onMs);
    delay(onMs);
    noTone(BUZZER_PIN);
    if (i + 1 < count) delay(offMs);
  }
#else
  Serial.printf("BEEP requested x%u (BUZZER_PIN disabled)\n", count);
#endif
}

void closeBarrier() {
  if (servoReady) gateServo.write(SERVO_CLOSED_ANGLE);
  if (expanderReady) setStatusLed(false);
  Serial.println("BARRIER: CLOSED");
}

bool openBarrier() {
  if (!servoReady || !expanderReady) {
    Serial.println("BARRIER: OPEN denied locally; servo/expander not ready");
    return false;
  }
  // Confirm the expander write before actuating the barrier.
  if (!setStatusLed(true)) {
    Serial.println("BARRIER: OPEN denied; status/IR expander write failed");
    return false;
  }
  gateServo.write(SERVO_OPEN_ANGLE);
  Serial.println("BARRIER: OPEN");
  return true;
}

void startWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  wifiRetryAt = millis() + wifiRetryMs[0];
  wifiRetryIndex = 0;
  showLCD("Connecting WiFi", "Barrier locked");
  closeBarrier();
}

void maintainWifi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiWasConnected) {
      wifiWasConnected = true;
      wifiRetryIndex = 0;
      Serial.print("Wi-Fi connected. ESP32 IP: ");
      Serial.println(WiFi.localIP());
      showLCD("Online", "Gate ready");
      beep(1, 70, 0);
    }
    return;
  }

  if (wifiWasConnected) {
    wifiWasConnected = false;
    closeBarrier();
    showLCD("Offline", "Barrier locked");
    beep(2, 100, 100);
    wifiRetryIndex = 0;
    wifiRetryAt = 0;
  }

  if (millis() >= wifiRetryAt) {
    Serial.printf("Wi-Fi reconnect attempt, backoff index %u\n", wifiRetryIndex);
    WiFi.disconnect(false, false);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    wifiRetryAt = millis() + wifiRetryMs[wifiRetryIndex];
    if (wifiRetryIndex < 5) wifiRetryIndex++;
  }
}

bool validParkingToken(const char *payload) {
  if (payload == nullptr || strlen(payload) != 24) return false;
  for (size_t i = 0; i < 24; ++i) {
    if (!isalnum(static_cast<unsigned char>(payload[i]))) return false;
  }
  return true;
}

GateReply sendScan(const String &gate, const String &qr) {
  GateReply reply = {false, false, "", "Backend unavailable"};
  if (WiFi.status() != WL_CONNECTED) return reply;

  HTTPClient http;
  WiFiClient plainClient;
  WiFiClientSecure secureClient;
  http.setConnectTimeout(3000);
  http.setTimeout(5000);

  const String endpoint = String(GATE_SCAN_URL);
  bool initialized = false;
  if (endpoint.startsWith("https://")) {
    if (GATE_ROOT_CA_CERT == nullptr) {
      reply.message = "TLS CA not configured";
      return reply;
    }
    secureClient.setCACert(GATE_ROOT_CA_CERT);
    initialized = http.begin(secureClient, endpoint);
  } else {
    initialized = http.begin(plainClient, endpoint);
  }
  if (!initialized) {
    reply.message = "HTTP init failed";
    return reply;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Key", GATE_DEVICE_KEY);

  StaticJsonDocument<128> requestDoc;
  requestDoc["gate"] = gate;
  requestDoc["qr"] = qr;
  String requestBody;
  serializeJson(requestDoc, requestBody);

  const int httpCode = http.POST(requestBody);
  const String responseBody = httpCode > 0 ? http.getString() : String();
  http.end();

  if (httpCode <= 0) {
    reply.message = "PC connection failed";
    Serial.printf("HTTP transport error: %s\n", http.errorToString(httpCode).c_str());
    return reply;
  }

  StaticJsonDocument<512> responseDoc;
  const DeserializationError parseError = deserializeJson(responseDoc, responseBody);
  if (parseError) {
    reply.message = "Invalid backend reply";
    Serial.printf("Backend HTTP %d, JSON error: %s\n", httpCode, parseError.c_str());
    return reply;
  }

  reply.ok = responseDoc["ok"] | false;
  reply.open = responseDoc["open"] | false;
  reply.slot = responseDoc["slot"] | "";
  reply.message = responseDoc["message"] | "Request denied";
  if (httpCode < 200 || httpCode >= 300 || !reply.ok || !reply.open) {
    reply.ok = false;
    reply.open = false;
  }
  Serial.printf("Backend HTTP %d: ok=%s open=%s slot=%s message=%s\n",
                httpCode, reply.ok ? "true" : "false",
                reply.open ? "true" : "false", reply.slot.c_str(),
                reply.message.c_str());
  return reply;
}

void qrReaderTask(void *parameter) {
  QRCodeData qrCodeData;
  char tokenBuffer[25];
  for (;;) {
    if (cameraReady && qrReader.receiveQrCode(&qrCodeData, 100) && qrCodeData.valid) {
      // Use payloadLen: the decoder returns a fixed byte buffer and its
      // explicit decoded length. Do not call strlen() on that buffer.
      const int payloadLength = qrCodeData.payloadLen;
      bool valid = (payloadLength == 24);
      if (valid) {
        for (int i = 0; i < payloadLength; ++i) {
          if (!isalnum(static_cast<unsigned char>(qrCodeData.payload[i]))) {
            valid = false;
            break;
          }
        }
      }

      if (valid) {
        memcpy(tokenBuffer, qrCodeData.payload, 24);
        tokenBuffer[24] = '\0';
        xQueueOverwrite(qrQueue, tokenBuffer);
      } else {
        Serial.printf("QR ignored: expected 24 alphanumeric characters; decoded length=%d\n",
                      payloadLength);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

void handleToken(const char *token) {
  if (gateState != Idle) return;

  // Do not consume a one-time token unless the local safety hardware is ready.
  if (!servoReady || !expanderReady) {
    showLCD("Hardware fault", "Gate locked");
    beep(3, 160, 100);
    Serial.println("Scan blocked: servo or PCF8574 unavailable");
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    showLCD("Offline", "Barrier locked");
    beep(2, 120, 100);
    return;
  }

  gateState = WaitingCloud;
  showLCD("QR detected", "Checking PC...");
  const GateReply reply = sendScan(String(GATE_TYPE), String(token));

  // Only a complete positive backend response can actuate the barrier.
  if (reply.ok && reply.open) {
    if (!openBarrier()) {
      showLCD("Hardware fault", "Gate locked");
      gateState = Idle;
      return;
    }

    showLCD("ACCESS GRANTED", reply.slot.length() ? "SLOT " + reply.slot : "Proceed");
    beep(1, 120, 0);
    vehicleBeamBroken = false;
    bool initialBeam = false;
    if (readVehicleSensor(initialBeam)) {
      stableBeamBroken = initialBeam;
      lastRawBeamBroken = initialBeam;
      beamChangedAt = millis();
    }
    vehicleOpenedAt = millis();
    gateState = WaitingForVehicle;
  } else {
    closeBarrier();
    showLCD("ACCESS DENIED", reply.message);
    beep(2, 180, 100);
    gateState = Idle;
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nSmart Parking Gate booting");
  Serial.printf("Gate type: %s\n", GATE_TYPE);

#if BUZZER_PIN >= 0
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
#endif

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(100000);

  const bool lcdPresent = i2cDevicePresent(LCD_I2C_ADDRESS);
  const bool expanderPresent = i2cDevicePresent(PCF8574_ADDRESS);

  if (expanderPresent) {
    Wire.beginTransmission(PCF8574_ADDRESS);
    Wire.write(pcfOutputLatch);
    expanderReady = Wire.endTransmission() == 0;
  }
  if (lcdPresent) {
    lcd.init();
    lcd.backlight();
  } else {
    Serial.printf("WARNING: LCD not detected at 0x%02X\n", LCD_I2C_ADDRESS);
  }
  if (!expanderReady) {
    Serial.printf("WARNING: PCF8574 not detected at 0x%02X\n", PCF8574_ADDRESS);
  }

#if SERVO_PIN >= 0
  gateServo.setPeriodHertz(50);
  servoReady = gateServo.attach(SERVO_PIN, 500, 2400);
#endif

  closeBarrier();
  showLCD("Starting", "QR camera...");

  qrQueue = xQueueCreate(1, 25);
  if (!qrQueue) {
    showLCD("FATAL ERROR", "QR queue");
    while (true) delay(1000);
  }

  const QRCodeReaderSetupErr cameraSetup = qrReader.setup();
  if (cameraSetup != SETUP_OK) {
    Serial.printf("Camera/QR setup failed: %d\n", static_cast<int>(cameraSetup));
    showLCD("Camera error", "Check PSRAM");
    closeBarrier();
    while (true) delay(1000);
  }
  qrReader.beginOnCore(1);
  cameraReady = true;
  xTaskCreatePinnedToCore(qrReaderTask, "qrReaderTask", 5 * 1024,
                          nullptr, 4, nullptr, 0);

  Serial.printf("Servo: %s | PCF8574: %s | LCD: %s\n",
                servoReady ? "ready" : "NOT READY",
                expanderReady ? "ready" : "NOT READY",
                lcdPresent ? "detected" : "NOT DETECTED");
  if (!servoReady || !expanderReady) {
    showLCD("Hardware fault", "Gate locked");
  }

  startWifi();
}

void loop() {
  maintainWifi();

  if (gateState == Idle) {
    char token[25] = {0};
    if (xQueueReceive(qrQueue, token, 0) == pdTRUE) {
      Serial.printf("Decoded 24-char token: %s\n", token);
      handleToken(token);
    }
  } else if (gateState == WaitingForVehicle) {
    bool rawBeamBroken = false;
    if (!readVehicleSensor(rawBeamBroken)) {
      closeBarrier();
      showLCD("Sensor fault", "Gate locked");
      gateState = Idle;
    } else {
      if (rawBeamBroken != lastRawBeamBroken) {
        lastRawBeamBroken = rawBeamBroken;
        beamChangedAt = millis();
      }
      // Debounce sensor transition before accepting beam-break / beam-clear.
      if (millis() - beamChangedAt >= IR_DEBOUNCE_MS
          && rawBeamBroken != stableBeamBroken) {
        stableBeamBroken = rawBeamBroken;
        if (stableBeamBroken) {
          vehicleBeamBroken = true;
        } else if (vehicleBeamBroken) {
          gateState = Closing;
        }
      }
      if (millis() - vehicleOpenedAt >= VEHICLE_WAIT_MS) {
        Serial.println("Vehicle passage safety timeout: closing barrier");
        gateState = Closing;
      }
    }
  } else if (gateState == Closing) {
    closeBarrier();
    showLCD("Gate closed", "Ready for QR");
    gateState = Idle;
  }

  delay(20);
}
