#pragma once

#include <ArduinoJson.h>

// Channels are stable IDs for the inputs and controls registered by this device.
// Each channel identifies one feature even when several features share a name.
// Use the same ID in registration and firmware lookups so readings and commands
// are routed to the correct feature.

constexpr char CHN_TEMP[] = "sht45Temperature";
constexpr char CHN_HUM[] = "sht45Humidity";
constexpr char CHN_LIGHT[] = "tsl2591Light";

JsonDocument buildFeatures();
