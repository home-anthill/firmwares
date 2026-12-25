#pragma once

#include <ArduinoJson.h>

// Channels are stable IDs for the inputs and controls registered by this device.
// Each channel identifies one feature even when several features share a name.
// Use the same ID in registration and firmware lookups so readings and commands
// are routed to the correct feature.

constexpr char CHN_PM1[] = "sen65Pm1";
constexpr char CHN_PM25[] = "sen65Pm25";
constexpr char CHN_PM4[] = "sen65Pm4";
constexpr char CHN_PM10[] = "sen65Pm10";
constexpr char CHN_HUM[] = "sen65Humidity";
constexpr char CHN_TEMP[] = "sen65Temperature";
constexpr char CHN_VOC_IDX[] = "sen65VocIndex";
constexpr char CHN_NOX_IDX[] = "sen65NoxIndex";

constexpr char PM_UNIT[] = "ug/m3";

JsonDocument buildFeatures();
