#include "device_features.h"

#include <HomeAnthillCore.h>

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  // SEN6x datasheet v1.0 (October 2026), sections 1.2-1.4: output ranges.
  // Section 4.8.6: steps reflect digital scaling, not measurement accuracy.
  // PM output extends to 6000 ug/m3; specified precision covers 0-1000 ug/m3.
  JsonObject pm1 = array.add<JsonObject>();
  pm1["type"] = "sensor";
  pm1["name"] = "pm1";
  // pm1["displayName"] = "pm1";
  pm1["channel"] = CHN_PM1;
  pm1["enable"] = true;
  pm1["order"] = 1;
  pm1["unit"] = "µg/m³";
  JsonObject pm1Spec = pm1["spec"].to<JsonObject>();
  pm1Spec["format"] = "float";
  pm1Spec["min"] = 0;
  pm1Spec["max"] = 6000;
  pm1Spec["step"] = 0.1;

  JsonObject pm25 = array.add<JsonObject>();
  pm25["type"] = "sensor";
  pm25["name"] = "pm25";
  // pm25["displayName"] = "pm25";
  pm25["channel"] = CHN_PM25;
  pm25["enable"] = true;
  pm25["order"] = 2;
  pm25["unit"] = "µg/m³";
  JsonObject pm25Spec = pm25["spec"].to<JsonObject>();
  pm25Spec["format"] = "float";
  pm25Spec["min"] = 0;
  pm25Spec["max"] = 6000;
  pm25Spec["step"] = 0.1;

  JsonObject pm4 = array.add<JsonObject>();
  pm4["type"] = "sensor";
  pm4["name"] = "pm4";
  // pm4["displayName"] = "pm4";
  pm4["channel"] = CHN_PM4;
  pm4["enable"] = true;
  pm4["order"] = 3;
  pm4["unit"] = "µg/m³";
  JsonObject pm4Spec = pm4["spec"].to<JsonObject>();
  pm4Spec["format"] = "float";
  pm4Spec["min"] = 0;
  pm4Spec["max"] = 6000;
  pm4Spec["step"] = 0.1;

  JsonObject pm10 = array.add<JsonObject>();
  pm10["type"] = "sensor";
  pm10["name"] = "pm10";
  // pm10["displayName"] = "pm10";
  pm10["channel"] = CHN_PM10;
  pm10["enable"] = true;
  pm10["order"] = 4;
  pm10["unit"] = "µg/m³";
  JsonObject pm10Spec = pm10["spec"].to<JsonObject>();
  pm10Spec["format"] = "float";
  pm10Spec["min"] = 0;
  pm10Spec["max"] = 6000;
  pm10Spec["step"] = 0.1;

  JsonObject temperature = array.add<JsonObject>();
  temperature["type"] = "sensor";
  temperature["name"] = "temperature";
  // temperature["displayName"] = "temperature";
  temperature["channel"] = CHN_TEMP;
  temperature["enable"] = true;
  temperature["order"] = 5;
  temperature["unit"] = "°C";
  JsonObject temperatureSpec = temperature["spec"].to<JsonObject>();
  temperatureSpec["format"] = "float";
  temperatureSpec["min"] = -40;
  temperatureSpec["max"] = 80;
  temperatureSpec["step"] = 0.005;

  JsonObject humidity = array.add<JsonObject>();
  humidity["type"] = "sensor";
  humidity["name"] = "humidity";
  // humidity["displayName"] = "humidity";
  humidity["channel"] = CHN_HUM;
  humidity["enable"] = true;
  humidity["order"] = 6;
  humidity["unit"] = "%";
  JsonObject humiditySpec = humidity["spec"].to<JsonObject>();
  humiditySpec["format"] = "float";
  humiditySpec["min"] = 0;
  humiditySpec["max"] = 100;
  humiditySpec["step"] = 0.01;

  JsonObject vocIndex = array.add<JsonObject>();
  vocIndex["type"] = "sensor";
  vocIndex["name"] = "vocIndex";
  // vocIndex["displayName"] = "vocIndex";
  vocIndex["channel"] = CHN_VOC_IDX;
  vocIndex["enable"] = true;
  vocIndex["order"] = 7;
  vocIndex["unit"] = "-";
  JsonObject vocIndexSpec = vocIndex["spec"].to<JsonObject>();
  vocIndexSpec["format"] = "float";
  vocIndexSpec["min"] = 1;
  vocIndexSpec["max"] = 500;
  vocIndexSpec["step"] = 0.1;

  JsonObject noxIndex = array.add<JsonObject>();
  noxIndex["type"] = "sensor";
  noxIndex["name"] = "noxIndex";
  // noxIndex["displayName"] = "noxIndex";
  noxIndex["channel"] = CHN_NOX_IDX;
  noxIndex["enable"] = true;
  noxIndex["order"] = 8;
  noxIndex["unit"] = "-";
  JsonObject noxIndexSpec = noxIndex["spec"].to<JsonObject>();
  noxIndexSpec["format"] = "float";
  noxIndexSpec["min"] = 1;
  noxIndexSpec["max"] = 500;
  noxIndexSpec["step"] = 0.1;

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["channel"] = ha::CHN_ONLINE;
  online["enable"] = true;
  online["order"] = 9;
  online["unit"] = "-";
  online["spec"]["format"] = "bool";

  return root;
}
