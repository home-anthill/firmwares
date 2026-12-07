#pragma once

#include <ArduinoJson.h>

// Channels are stable IDs for the inputs and controls registered by this device.
// Each channel identifies one feature even when several features share a name.
// Use the same ID in registration and firmware lookups so readings and commands
// are routed to the correct feature.

constexpr char CHN_TEMP[] = "mcp9601Temperature";
constexpr char CHN_TEMP_STATUS[] = "mcp9601Status";

JsonDocument buildFeatures();
