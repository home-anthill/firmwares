#pragma once

// Device identity used for registration and controller command validation.
#define MANUFACTURER "ks89"
#define MODEL "airquality-pir"

// Set false to bypass WiFi, MQTT, registration and all online features.
#define ONLINE_FEATURES_ENABLED true

// OLED hardware support. When false, shared display operations do not touch hardware.
// HomeAnthillDisplay and its OLED build dependencies are still compiled.
// Use OLED_RESET=-1 to connect OLED reset to the board reset.
#define OLED_DISPLAY true
#define OLED_RESET -1 

// Optional GPIO button for display power saving/restart controls.
// When false, the display stays on and the button pin is not configured.
#define DISPLAY_BUTTON_ENABLED true
#define DISPLAY_BUTTON_PIN 42

// I2C configuration
#define I2C_SDA 39
#define I2C_SCL 40

// Default ESP32 DevModule C configuration
#define BOARD_RGB_LED_PIN 38
// STATUS LEDs
#define BOARD_GREEN_LED_PIN 10
#define BOARD_YELLOW_LED_PIN 12

// Specific device configuration
#define MOTION_PIN 5
#define MOTION_UART_TX 6
#define MOTION_UART_RX 7
