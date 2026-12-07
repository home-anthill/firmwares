#pragma once

#include <ArduinoJson.h>

// Channels are stable IDs for the inputs and controls registered by this device.
// Each channel identifies one feature even when several features share a name.
// Use the same ID in registration and firmware lookups so readings and commands
// are routed to the correct feature.

constexpr char CHN_CO2[] = "scd43Co2";
constexpr char CHN_AIRPRESSURE[] = "bme688Pressure";
constexpr char CHN_ALTITUDE[] = "bme688Altitude";
constexpr char CHN_IAQ[] = "bme688Iaq";
constexpr char CHN_VOC[] = "bme688Voc";
constexpr char CHN_ECO2[] = "bme688Eco2";

JsonDocument buildFeatures();
