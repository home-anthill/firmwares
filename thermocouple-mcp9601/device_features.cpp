#include <HomeAnthillCore.h>
#include "config.h"
#include "device_features.h"

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  JsonObject temperature = array.add<JsonObject>();
  temperature["type"] = "sensor";
  temperature["name"] = "temperature";
  // temperature["displayName"] = "temperature";
  temperature["channel"] = CHN_TEMP;
  temperature["enable"] = true;
  temperature["order"] = 1;
  temperature["unit"] = "°C";
  // Use the same probe limits for registration and reading validation.
  temperature["spec"]["format"] = "float";
  temperature["spec"]["min"] = THERMOCOUPLE_MIN_C;
  temperature["spec"]["max"] = THERMOCOUPLE_MAX_C;
  temperature["spec"]["step"] = 0.0625;

  JsonObject temperature_status = array.add<JsonObject>();
  temperature_status["type"] = "sensor";
  temperature_status["name"] = "temperatureStatus";
  // temperature_status["displayName"] = "temperatureStatus";
  temperature_status["channel"] = CHN_TEMP_STATUS;
  temperature_status["enable"] = true;
  temperature_status["order"] = 2;
  temperature_status["unit"] = "-";
  temperature_status["spec"]["format"] = "int";
  temperature_status["spec"]["min"] = 0;
  temperature_status["spec"]["max"] = 7;
  temperature_status["spec"]["step"] = 1;

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["channel"] = ha::CHN_ONLINE;
  online["enable"] = true;
  online["order"] = 3;
  online["unit"] = "-";
  online["spec"]["format"] = "bool";

  return root;
}
