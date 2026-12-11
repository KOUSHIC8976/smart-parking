#pragma once

// Hardware pin mapping is intentionally TBD until bench wiring. Replace each
// -1 with the verified GPIO. Check the ESP32-CAM AI Thinker pinout carefully:
// camera GPIOs are already occupied and must not be reused.
#define SERVO_PIN          -1
#define VEHICLE_SENSOR_PIN -1
#define BUZZER_PIN         -1
#define STATUS_LED_PIN     -1

// Explicit I2C pins for the LCD (TBD until bench wiring).
// Do NOT use default ESP32 I2C pins (GPIO 21/22): they conflict with the
// AI Thinker ESP32-CAM camera interface.
#define I2C_SDA_PIN        -1
#define I2C_SCL_PIN        -1

// Set to -1 if the LCD will not be connected during testing.
#define LCD_I2C_ADDRESS 0x27
#define LCD_COLUMNS     16
#define LCD_ROWS        2

#define SERVO_CLOSED_ANGLE 0
#define SERVO_OPEN_ANGLE   90
#define VEHICLE_WAIT_MS    10000UL
