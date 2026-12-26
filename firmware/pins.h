#pragma once

// AI-Thinker ESP32-CAM proposal for this project.
// GPIO13/14 are also microSD pins: do not use the microSD socket while this
// I2C wiring is connected. GPIO2 is a strapping/SD pin; disconnect servo signal
// during flashing and make sure the servo board cannot pull it HIGH at reset.
#define I2C_SDA_PIN 13
#define I2C_SCL_PIN 14

#define SERVO_PIN 2
#define SERVO_CLOSED_ANGLE 0
#define SERVO_OPEN_ANGLE 90

// The project specification lists a PCF8574-compatible expander at 0x26 and
// a 16x2 I2C LCD at 0x27. Confirm the IC marking and run an I2C scan first.
#define PCF8574_ADDRESS 0x26
#define LCD_I2C_ADDRESS 0x27
#define LCD_COLUMNS 16
#define LCD_ROWS 2

// PCF8574 P0 is used as an input. P1 drives an ACTIVE buzzer through BC547B;
// P2 drives the status LED through its current-limiting resistor.
#define PCF_IR_BIT 0
#define PCF_BUZZER_BIT 1
#define PCF_STATUS_LED_BIT 2
#define VEHICLE_SENSOR_ACTIVE_LOW 1

// Gate closes after beam-break then beam-clear, or after this safety limit.
#define VEHICLE_WAIT_MS 10000UL

// Active buzzer only. A passive piezo needs a PWM-capable transistor drive.
