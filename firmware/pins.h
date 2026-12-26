#pragma once

// AI-Thinker ESP32-CAM proposal for this project.
// GPIO13/14 are used as I2C and overlap microSD pins; do not use the SD socket.
// GPIO2 is a strapping/SD pin. Disconnect the servo signal during flashing and
// confirm the servo driver does not pull GPIO2 high at reset.
// GPIO4 drives the BC547B buzzer transistor and also controls the onboard flash LED.
#define I2C_SDA_PIN 13
#define I2C_SCL_PIN 14

#define SERVO_PIN 2
#define BUZZER_PIN 4
#define SERVO_CLOSED_ANGLE 0
#define SERVO_OPEN_ANGLE 90

// Project list/photo: PCF8574-compatible expander at 0x26, 16x2 LCD at 0x27.
// Confirm exact IC marking and run an I2C scan before wiring.
#define PCF8574_ADDRESS 0x26
#define LCD_I2C_ADDRESS 0x27
#define LCD_COLUMNS 16
#define LCD_ROWS 2

// PCF8574 P0 = IR sensor digital input (kept HIGH/released).
// PCF8574 P2 = active-low status LED; connect LED+resistor from 3V3 to P2.
// P1 is intentionally unused. GPIO4 -> series base resistor -> BC547B base.
#define PCF_IR_BIT 0
#define PCF_STATUS_LED_BIT 2
#define STATUS_LED_ACTIVE_LOW 1
#define VEHICLE_SENSOR_ACTIVE_LOW 1
#define IR_DEBOUNCE_MS 50UL

// Beam-break -> beam-clear closes barrier; 10 s maximum open fallback.
#define VEHICLE_WAIT_MS 10000UL
