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
LiquidCrystal_I2C lcd(LCD_I2C_ADDRESS, LCD_COLUMNS, LCD_ROWS);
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

void showLCD(const String &line1, const String &line2) {
  Serial.printf("LCD: %-16s | %-16s\n", line1.c_str(), line2.c_str());
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1.substring(0, LCD_COLUMNS));
  lcd.setCursor(0, 1);
  lcd.print(line2.substring(0, LCD_COLUMNS));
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

bool vehiclePassed() {
  // Configure the sensor as active LOW when wiring is finalized. Until then,
  // the 10-second safety timeout closes the barrier automatically.
  if (VEHICLE_SENSOR_PIN < 0) return false;
  return digitalRead(VEHICLE_SENSOR_PIN) == LOW;
}

bool connectWifi() {
  if (WiFi.status() == WL_CONNECTED) {
    online = true;
    offlineShown = false;
    return true;
  }

  online = false;
  showLCD("Offline", "Reconnecting...");
  closeBarrier();

  const unsigned long waits[] = {1000, 2000, 4000, 8000, 16000, 30000};
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  for (unsigned int i = 0; i < sizeof(waits) / sizeof(waits[0]); i++) {
    const unsigned long started = millis();
    while (millis() - started < waits[i]) {
      if (WiFi.status() == WL_CONNECTED) {
        online = true;
        offlineShown = false;
        Serial.print("Wi-Fi connected. IP: ");
        Serial.println(WiFi.localIP());
        showLCD("Online", "Gate ready");
        beep(2200, 80);
        return true;
      }
      delay(100);
    }
    Serial.printf("Wi-Fi retry wait %lu ms completed\n", waits[i]);
  }

  online = false;
  if (!offlineShown) {
    showLCD("Offline", "Barrier locked");
    beep(500, 350);
    offlineShown = true;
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

  Wire.begin();
  lcd.init();
  lcd.backlight();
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

  connectWifi();
  gateState = Idle;
  showLCD("Gate ready", online ? "Scan your QR" : "Offline");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    online = false;
    connectWifi();
  } else {
    online = true;
  }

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
    showLCD("Gate closed", "Ready for QR");
    gateState = Idle;
  }

  delay(20);
}
