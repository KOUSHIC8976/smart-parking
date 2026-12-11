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

#include "config.h"  // Create this by copying config.h.example.
#include "pins.h"

#if !defined(WIFI_SSID) || !defined(WIFI_PASSWORD) || !defined(GATE_DEVICE_KEY)
#error "Copy config.h.example to config.h and fill in the Wi-Fi/device configuration."
#endif

#ifndef GATE_TYPE
#error "Set GATE_TYPE to entry or exit in config.h."
#endif

ESP32QRCodeReader qrReader(CAMERA_MODEL_AI_THINKER);
#if defined(LCD_I2C_ADDRESS) && (LCD_I2C_ADDRESS >= 0)
LiquidCrystal_I2C lcd(LCD_I2C_ADDRESS, LCD_COLUMNS, LCD_ROWS);
#endif
bool lcdReady = false;
Servo gateServo;

// QR reader runs on its own FreeRTOS task. A one-element queue keeps the main
// loop responsive while the camera decoder works on core 1.
QueueHandle_t qrQueue = nullptr;

struct GateReply {
  bool ok;
  bool open;
  String slot;
  String message;
};

enum GateState {
  Idle,
  Scanned,
  WaitingCloud,
  Open,
  WaitingForVehicle,
  Closing
};

GateState gateState = Idle;
unsigned long stateStartedAt = 0;
bool online = false;
bool offlineShown = false;
bool vehicleBeamBroken = false;

// Non-blocking Wi-Fi reconnect backoff schedule (1, 2, 4, 8, 16, 30 seconds).
const unsigned long WIFI_BACKOFF_MS[] = {1000, 2000, 4000, 8000, 16000, 30000};
const size_t WIFI_BACKOFF_COUNT = sizeof(WIFI_BACKOFF_MS) / sizeof(WIFI_BACKOFF_MS[0]);
size_t wifiBackoffIndex = 0;
unsigned long nextWifiRetryAt = 0;
bool wifiRetryArmed = false;

void showLCD(const String &line1, const String &line2) {
  Serial.printf("LCD: %-16s | %-16s\n", line1.c_str(), line2.c_str());
#if defined(LCD_I2C_ADDRESS) && (LCD_I2C_ADDRESS >= 0)
  if (!lcdReady) return;
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1.substring(0, LCD_COLUMNS));
  lcd.setCursor(0, 1);
  lcd.print(line2.substring(0, LCD_COLUMNS));
#endif
}

void beep(unsigned int frequency = 1800, unsigned int durationMs = 120) {
  if (BUZZER_PIN >= 0) {
    tone(BUZZER_PIN, frequency, durationMs);
  }
  Serial.printf("BEEP: %u Hz for %u ms\n", frequency, durationMs);
}

void openBarrier() {
  if (SERVO_PIN >= 0) gateServo.write(SERVO_OPEN_ANGLE);
  if (STATUS_LED_PIN >= 0) digitalWrite(STATUS_LED_PIN, HIGH);
  Serial.println("BARRIER: OPEN command");
}

void closeBarrier() {
  if (SERVO_PIN >= 0) gateServo.write(SERVO_CLOSED_ANGLE);
  if (STATUS_LED_PIN >= 0) digitalWrite(STATUS_LED_PIN, LOW);
  Serial.println("BARRIER: CLOSED command");
}

void resetVehicleSensorState() {
  vehicleBeamBroken = false;
}

void flushQrQueue() {
  if (qrQueue != nullptr) {
    xQueueReset(qrQueue);
  }
}

bool vehiclePassed() {
  // Active-LOW IR sensor: wait for beam-break (HIGH -> LOW) followed by
  // beam-clear (LOW -> HIGH) so the barrier closes only after the vehicle
  // clears the sensor. Until VEHICLE_SENSOR_PIN is wired, return false so
  // VEHICLE_WAIT_MS (10s) closes the barrier automatically.
  if (VEHICLE_SENSOR_PIN < 0) return false;
  const bool beamBlocked = (digitalRead(VEHICLE_SENSOR_PIN) == LOW);
  if (beamBlocked) {
    vehicleBeamBroken = true;
    return false;
  }
  if (vehicleBeamBroken) {
    vehicleBeamBroken = false;
    return true;
  }
  return false;
}

bool maintainWifi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!online) {
      online = true;
      offlineShown = false;
      wifiRetryArmed = false;
      wifiBackoffIndex = 0;
      Serial.print("Wi-Fi connected. IP: ");
      Serial.println(WiFi.localIP());
      if (gateState == Idle) {
        showLCD("Online", "Gate ready");
      }
      beep(2200, 80);
    }
    return true;
  }

  online = false;

  // Never abruptly drop the barrier while a vehicle is actively transiting.
  if (gateState == Idle) {
    closeBarrier();
    if (!offlineShown) {
      showLCD("Offline", "Reconnecting...");
      beep(500, 350);
      offlineShown = true;
    }
  }

  const unsigned long now = millis();
  if (!wifiRetryArmed || (long)(now - nextWifiRetryAt) >= 0) {
    const unsigned long waitMs = WIFI_BACKOFF_MS[wifiBackoffIndex];
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.printf("Wi-Fi reconnect attempt (next backoff %lu ms)\n", waitMs);
    nextWifiRetryAt = now + waitMs;
    wifiRetryArmed = true;

    if (wifiBackoffIndex + 1 < WIFI_BACKOFF_COUNT) {
      wifiBackoffIndex++;
    } else if (gateState == Idle) {
      showLCD("Offline", "Barrier locked");
    }
  }

  return false;
}

GateReply sendScan(const String &gate, const String &qr) {
  GateReply reply = {false, false, "", "Offline"};
  if (WiFi.status() != WL_CONNECTED) {
    online = false;
    return reply;
  }

  HTTPClient http;
  WiFiClient plainClient;
  WiFiClientSecure secureClient;
  http.setTimeout(5000);
  const String endpoint = String(GATE_SCAN_URL);
  bool initialized = false;
  if (endpoint.startsWith("https://")) {
    // Require an explicit trusted root CA before opening a TLS connection.
    // Certificate checks are never disabled in this firmware.
    if (GATE_ROOT_CA_CERT == nullptr) {
      reply.message = "TLS root CA not configured";
      return reply;
    }
    secureClient.setCACert(GATE_ROOT_CA_CERT);
    initialized = http.begin(secureClient, endpoint);
  } else {
    initialized = http.begin(plainClient, endpoint);
  }
  if (!initialized) {
    reply.message = "Could not initialize HTTP";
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
  if (httpCode <= 0) {
    reply.message = "Cloud connection failed";
    http.end();
    return reply;
  }

  const String responseBody = http.getString();
  http.end();

  StaticJsonDocument<512> responseDoc;
  const DeserializationError parseError = deserializeJson(responseDoc, responseBody);
  if (parseError) {
    reply.message = "Invalid cloud reply";
    return reply;
  }

  reply.ok = responseDoc["ok"] | false;
  reply.open = responseDoc["open"] | false;
  reply.slot = responseDoc["slot"] | "";
  reply.message = responseDoc["message"] | "No message";
  return reply;
}

void qrReaderTask(void *parameter) {
  QRCodeData qrCodeData;
  char tokenBuffer[25];

  while (true) {
    if (qrReader.receiveQrCode(&qrCodeData, 100)) {
      if (qrCodeData.valid) {
        const char *payload = (const char *)qrCodeData.payload;
        const size_t length = strlen(payload);
        if (length == 24) {
          bool valid = true;
          for (size_t i = 0; i < length; i++) {
            if (!isalnum((unsigned char)payload[i])) valid = false;
          }
          if (valid) {
            memcpy(tokenBuffer, payload, 24);
            tokenBuffer[24] = '\0';
            xQueueOverwrite(qrQueue, tokenBuffer);
          } else {
            Serial.println("QR ignored: invalid token characters");
          }
        } else {
          Serial.printf("QR ignored: expected 24 characters, got %u\n", (unsigned int)length);
        }
      } else {
        Serial.println("QR decoder returned an invalid payload");
      }
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("Smart Parking Gate firmware starting");
  Serial.printf("Gate type: %s\n", GATE_TYPE);

  if (BUZZER_PIN >= 0) pinMode(BUZZER_PIN, OUTPUT);
  if (STATUS_LED_PIN >= 0) pinMode(STATUS_LED_PIN, OUTPUT);
  if (VEHICLE_SENSOR_PIN >= 0) pinMode(VEHICLE_SENSOR_PIN, INPUT_PULLUP);
  if (SERVO_PIN >= 0) {
    gateServo.setPeriodHertz(50);
    gateServo.attach(SERVO_PIN, 500, 2400);
  }

#if defined(LCD_I2C_ADDRESS) && (LCD_I2C_ADDRESS >= 0)
  if (I2C_SDA_PIN >= 0 && I2C_SCL_PIN >= 0) {
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
    lcd.init();
    lcd.backlight();
    lcdReady = true;
  } else {
    Serial.println("LCD skipped: configure I2C_SDA_PIN and I2C_SCL_PIN in pins.h");
  }
#else
  Serial.println("LCD disabled (LCD_I2C_ADDRESS < 0)");
#endif
  closeBarrier();
  showLCD("Starting", "QR reader...");

  qrQueue = xQueueCreate(1, 25);
  if (qrQueue == nullptr) {
    Serial.println("FATAL: unable to create QR queue");
    showLCD("System error", "QR queue failed");
    while (true) delay(1000);
  }

  qrReader.setup();
  qrReader.beginOnCore(1);
  xTaskCreate(qrReaderTask, "qrReaderTask", 4 * 1024, nullptr, 4, nullptr);

  gateState = Idle;
  maintainWifi();
  showLCD("Gate ready", online ? "Scan your QR" : "Offline");
}

void loop() {
  maintainWifi();

  if (gateState == Idle) {
    char scannedToken[25] = {0};
    if (xQueueReceive(qrQueue, scannedToken, 0) == pdTRUE) {
      Serial.printf("QR scanned: %s\n", scannedToken);
      if (!online) {
        showLCD("Offline", "Barrier locked");
        beep(500, 250);
        gateState = Idle;
      } else {
        gateState = Scanned;
        stateStartedAt = millis();
        // Store for the next state without keeping an unbounded String queue.
        static char activeToken[25];
        memcpy(activeToken, scannedToken, sizeof(activeToken));
        showLCD("QR detected", "Checking...");
        gateState = WaitingCloud;
        const GateReply reply = sendScan(String(GATE_TYPE), String(activeToken));

        if (reply.ok && reply.open) {
          gateState = Open;
          showLCD("Access granted", reply.slot.length() ? reply.slot : "Proceed");
          beep(2400, 100);
          openBarrier();
          resetVehicleSensorState();
          gateState = WaitingForVehicle;
          stateStartedAt = millis();
        } else {
          closeBarrier();
          showLCD("Access denied", reply.message);
          beep(450, 300);
          gateState = Idle;
        }
      }
    }
  } else if (gateState == WaitingForVehicle) {
    if (vehiclePassed() || millis() - stateStartedAt >= VEHICLE_WAIT_MS) {
      gateState = Closing;
    }
  } else if (gateState == Closing) {
    closeBarrier();
    resetVehicleSensorState();
    flushQrQueue();
    showLCD("Gate closed", "Ready for QR");
    gateState = Idle;
  }

  delay(20);
}
