#include "device_features.h"

#include <HomeAnthillCore.h>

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
  JsonObject temperatureSpec = temperature["spec"].to<JsonObject>();
  temperatureSpec["format"] = "float";
  temperatureSpec["min"] = -40; // SHT45 datasheet
  temperatureSpec["max"] = 125; // SHT45 datasheet
  temperatureSpec["step"] = 0.01; // SHT45 datasheet

  JsonObject humidity = array.add<JsonObject>();
  humidity["type"] = "sensor";
  humidity["name"] = "humidity";
  // humidity["displayName"] = "humidity";
  humidity["channel"] = CHN_HUM;
  humidity["enable"] = true;
  humidity["order"] = 2;
  humidity["unit"] = "%";
  JsonObject humiditySpec = humidity["spec"].to<JsonObject>();
  humiditySpec["format"] = "float";
  humiditySpec["min"] = 0;
  humiditySpec["max"] = 100;
  humiditySpec["step"] = 0.01; // SHT45 datasheet

  JsonObject light = array.add<JsonObject>();
  light["type"] = "sensor";
  light["name"] = "light";
  // light["displayName"] = "light";
  light["channel"] = CHN_LIGHT;
  light["enable"] = true;
  light["order"] = 3;
  light["unit"] = "lux";
  // I decided to show only int values for simplicity,
  // while instead the sensor could read float with a step 0.001
  JsonObject lightSpec = light["spec"].to<JsonObject>();
  lightSpec["format"] = "int";
  lightSpec["min"] = 0;
  lightSpec["max"] = 88000;
  lightSpec["step"] = 1;

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["channel"] = ha::CHN_ONLINE;
  online["enable"] = true;
  online["order"] = 4;
  online["unit"] = "-";
  JsonObject onlineSpec = online["spec"].to<JsonObject>();
  onlineSpec["format"] = "bool";

  return root;
}
