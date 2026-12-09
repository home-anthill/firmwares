#pragma once

#include <ArduinoJson.h>

// Channels are stable IDs for the inputs and controls registered by this device.
// Each channel identifies one feature even when several features share a name.
// Use the same ID in registration and firmware lookups so readings and commands
// are routed to the correct feature.

constexpr char CHN_ON[] = "acPower";
constexpr char CHN_SETPOINT[] = "acSetpoint";
constexpr char CHN_MODE[] = "acMode";
constexpr char CHN_FAN_SPEED[] = "acFanSpeed";
constexpr char CHN_REBOOT[] = "reboot";

JsonDocument buildFeatures();
