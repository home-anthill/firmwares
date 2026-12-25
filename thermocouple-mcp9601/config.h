#pragma once

// Device identity used for registration and controller command validation.
#define MANUFACTURER "ks89"
#define MODEL "thermocouple"

// Set false to bypass WiFi, MQTT, registration and all online features.
#define ONLINE_FEATURES_ENABLED true

// OLED hardware support. When false, shared display operations do not touch hardware.
// HomeAnthillDisplay and its OLED build dependencies are still compiled.
// Use OLED_RESET=-1 to connect OLED reset to the board reset.
#define OLED_DISPLAY true
#define OLED_RESET -1 

// Optional GPIO button for display power saving/restart controls.
// When false, the display stays on and the button pin is not configured.
#define DISPLAY_BUTTON_ENABLED false
#define DISPLAY_BUTTON_PIN 42

// I2C configuration
#define I2C_SDA 39 // 8 on ha v1.0
#define I2C_SCL 40 // 9 on ha v1.0

// Default ESP32 DevModule C configuration
#define BOARD_RGB_LED_PIN 38
// STATUS LEDs
#define BOARD_GREEN_LED_PIN 10
#define BOARD_YELLOW_LED_PIN 12

// MCP9601 converter address.
#define THERMOCOUPLE_I2C_ADDRESS 0x67

// Probe type: K, J, T, N, S, E, B or R (uppercase character).
#ifndef THERMOCOUPLE_TYPE
#define THERMOCOUPLE_TYPE 'K'
#endif

// Duration of a run of faulty samples before publishing an alarm.
constexpr unsigned long TEMPERATURE_FAULT_CONFIRM_MS = 30000UL;

// DS20005426J specified accuracy ranges. The probe may have narrower limits.
#if THERMOCOUPLE_TYPE == 'K'
#define THERMOCOUPLE_DRIVER_TYPE MCP9600_TYPE_K
#define THERMOCOUPLE_MIN_C -200
#define THERMOCOUPLE_MAX_C 1372
#elif THERMOCOUPLE_TYPE == 'J'
#define THERMOCOUPLE_DRIVER_TYPE MCP9600_TYPE_J
#define THERMOCOUPLE_MIN_C -150
#define THERMOCOUPLE_MAX_C 1200
#elif THERMOCOUPLE_TYPE == 'T'
#define THERMOCOUPLE_DRIVER_TYPE MCP9600_TYPE_T
#define THERMOCOUPLE_MIN_C -200
#define THERMOCOUPLE_MAX_C 400
#elif THERMOCOUPLE_TYPE == 'N'
#define THERMOCOUPLE_DRIVER_TYPE MCP9600_TYPE_N
#define THERMOCOUPLE_MIN_C -150
#define THERMOCOUPLE_MAX_C 1300
#elif THERMOCOUPLE_TYPE == 'S'
#define THERMOCOUPLE_DRIVER_TYPE MCP9600_TYPE_S
#define THERMOCOUPLE_MIN_C 250
#define THERMOCOUPLE_MAX_C 1664
#elif THERMOCOUPLE_TYPE == 'E'
#define THERMOCOUPLE_DRIVER_TYPE MCP9600_TYPE_E
#define THERMOCOUPLE_MIN_C -200
#define THERMOCOUPLE_MAX_C 1000
#elif THERMOCOUPLE_TYPE == 'B'
#define THERMOCOUPLE_DRIVER_TYPE MCP9600_TYPE_B
#define THERMOCOUPLE_MIN_C 1000
#define THERMOCOUPLE_MAX_C 1800
#elif THERMOCOUPLE_TYPE == 'R'
#define THERMOCOUPLE_DRIVER_TYPE MCP9600_TYPE_R
#define THERMOCOUPLE_MIN_C 250
#define THERMOCOUPLE_MAX_C 1664
#else
#error "THERMOCOUPLE_TYPE must be K, J, T, N, S, E, B or R as an uppercase character"
#endif
