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
bool wifiWasConnected = false;
bool vehicleBeamBroken = false;
unsigned long vehicleOpenedAt = 0;
unsigned long wifiRetryAt = 0;
uint8_t wifiRetryIndex = 0;
const uint32_t wifiRetryMs[] = {1000, 2000, 4000, 8000, 16000, 30000};

void showLCD(const String &line1, const String &line2) {
  Serial.printf("LCD: %-16s | %-16s\n", line1.c_str(), line2.c_str());
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1.substring(0, LCD_COLUMNS));
  lcd.setCursor(0, 1);
  lcd.print(line2.substring(0, LCD_COLUMNS));
}

void beep(unsigned int frequency = 1800, unsigned int durationMs = 120) {
#if BUZZER_PIN >= 0
  tone(BUZZER_PIN, frequency, durationMs);
#endif
  Serial.printf("BEEP: %u Hz for %u ms\n", frequency, durationMs);
}

void closeBarrier() {
  if (servoReady) gateServo.write(SERVO_CLOSED_ANGLE);
#if STATUS_LED_PIN >= 0
  digitalWrite(STATUS_LED_PIN, LOW);
#endif
  Serial.println("BARRIER: CLOSED");
}

void openBarrier() {
  if (!servoReady) {
    Serial.println("ERROR: servo is not configured; refusing to report physical opening");
    return;
  }
  gateServo.write(SERVO_OPEN_ANGLE);
#if STATUS_LED_PIN >= 0
  digitalWrite(STATUS_LED_PIN, HIGH);
#endif
  Serial.println("BARRIER: OPEN");
}

bool readBeamBroken() {
#if VEHICLE_SENSOR_PIN >= 0
  const int raw = digitalRead(VEHICLE_SENSOR_PIN);
  return VEHICLE_SENSOR_ACTIVE_LOW ? (raw == LOW) : (raw == HIGH);
#else
  return false;
#endif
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
      Serial.print("Wi-Fi connected. IP: ");
      Serial.println(WiFi.localIP());
      showLCD("Online", "Gate ready");
      beep(2200, 80);
    }
    return;
  }

  if (wifiWasConnected) {
    wifiWasConnected = false;
    closeBarrier();
    showLCD("Offline", "Barrier locked");
    beep(500, 250);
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
      const char *payload = reinterpret_cast<const char *>(qrCodeData.payload);
      if (validParkingToken(payload)) {
        memcpy(tokenBuffer, payload, 24);
        tokenBuffer[24] = '\0';
        xQueueOverwrite(qrQueue, tokenBuffer);
      } else {
        Serial.printf("QR ignored: expected 24 alphanumeric characters; got: %s\n",
                      payload ? payload : "(null)");
      }
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

void handleToken(const char *token) {
  if (gateState != Idle) return;
  if (WiFi.status() != WL_CONNECTED) {
    showLCD("Offline", "Barrier locked");
    beep(500, 250);
    return;
  }

  gateState = WaitingCloud;
  showLCD("QR detected", "Checking PC...");
  const GateReply reply = sendScan(String(GATE_TYPE), String(token));

  // Fail closed: no open unless PC returns a complete positive authorization.
  if (reply.ok && reply.open) {
    if (!servoReady) {
      showLCD("Hardware error", "Servo unavailable");
      beep(400, 500);
      gateState = Idle;
      return;
    }
    openBarrier();
    showLCD("ACCESS GRANTED", reply.slot.length() ? "SLOT " + reply.slot : "Proceed");
    beep(2400, 100);
    vehicleBeamBroken = false;
    vehicleOpenedAt = millis();
    gateState = WaitingForVehicle;
  } else {
    closeBarrier();
    showLCD("ACCESS DENIED", reply.message);
    beep(450, 300);
    gateState = Idle;
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nSmart Parking Gate booting");
  Serial.printf("Gate type: %s\n", GATE_TYPE);

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  lcd.init();
  lcd.backlight();

#if BUZZER_PIN >= 0
  pinMode(BUZZER_PIN, OUTPUT);
#endif
#if STATUS_LED_PIN >= 0
  pinMode(STATUS_LED_PIN, OUTPUT);
#endif
#if VEHICLE_SENSOR_PIN >= 0
  pinMode(VEHICLE_SENSOR_PIN, INPUT_PULLUP);
#endif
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

  qrReader.setup();
  qrReader.beginOnCore(1);
  cameraReady = true;
  xTaskCreatePinnedToCore(qrReaderTask, "qrReaderTask", 5 * 1024,
                          nullptr, 4, nullptr, 0);

  if (!servoReady) Serial.println("WARNING: SERVO_PIN unset; actuation disabled");
  startWifi();
}

void loop() {
  maintainWifi();

  if (gateState == Idle) {
    char token[25] = {0};
    if (xQueueReceive(qrQueue, token, 0) == pdTRUE) {
      Serial.printf("Decoded token: %s\n", token);
      handleToken(token);
    }
  } else if (gateState == WaitingForVehicle) {
    const bool beamBrokenNow = readBeamBroken();
#if VEHICLE_SENSOR_PIN >= 0
    if (beamBrokenNow) vehicleBeamBroken = true;
    // Barrier closes after a complete beam-break followed by beam-clear.
    if (vehicleBeamBroken && !beamBrokenNow) gateState = Closing;
#else
    (void)beamBrokenNow;
#endif
    if (millis() - vehicleOpenedAt >= VEHICLE_WAIT_MS) {
      Serial.println("Vehicle passage safety timeout: closing barrier");
      gateState = Closing;
    }
  } else if (gateState == Closing) {
    closeBarrier();
    showLCD("Gate closed", "Ready for QR");
    gateState = Idle;
  }

  delay(20);
}
