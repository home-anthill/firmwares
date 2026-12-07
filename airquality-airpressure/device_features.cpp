#include "device_features.h"

#include <HomeAnthillCore.h>

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  JsonObject co2 = array.add<JsonObject>();
  co2["type"] = "sensor";
  co2["name"] = "co2";
  // co2["displayName"] = "co2";
  co2["channel"] = CHN_CO2;
  co2["enable"] = true;
  co2["order"] = 1;
  co2["unit"] = "ppm";
  JsonObject co2Spec = co2["spec"].to<JsonObject>();
  co2Spec["format"] = "int";
  co2Spec["min"] = 0;
  co2Spec["max"] = 40000;
  co2Spec["step"] = 1;

  JsonObject airpressure = array.add<JsonObject>();
  airpressure["type"] = "sensor";
  airpressure["name"] = "airpressure";
  // airpressure["displayName"] = "airpressure";
  airpressure["channel"] = CHN_AIRPRESSURE;
  airpressure["enable"] = true;
  airpressure["order"] = 2;
  airpressure["unit"] = "hPa";
  JsonObject airpressureSpec = airpressure["spec"].to<JsonObject>();
  airpressureSpec["format"] = "float";
  airpressureSpec["min"] = 300;
  airpressureSpec["max"] = 1100;
  airpressureSpec["step"] = 0.01;

  JsonObject altitude = array.add<JsonObject>();
  altitude["type"] = "sensor";
  altitude["name"] = "altitude";
  // altitude["displayName"] = "altitude";
  altitude["channel"] = CHN_ALTITUDE;
  altitude["enable"] = true;
  altitude["order"] = 3;
  altitude["unit"] = "m";
  JsonObject altitudeSpec = altitude["spec"].to<JsonObject>();
  altitudeSpec["format"] = "float";
  altitudeSpec["min"] = -1000;
  altitudeSpec["max"] = 10000;
  altitudeSpec["step"] = 0.5;

  JsonObject iaq = array.add<JsonObject>();
  iaq["type"] = "sensor";
  iaq["name"] = "iaq";
  // iaq["displayName"] = "iaq";
  iaq["channel"] = CHN_IAQ;
  iaq["enable"] = true;
  iaq["order"] = 4;
  iaq["unit"] = "IAQ";
  JsonObject iaqSpec = iaq["spec"].to<JsonObject>();
  iaqSpec["format"] = "float";
  iaqSpec["min"] = 0;
  iaqSpec["max"] = 500;
  iaqSpec["step"] = 1;

  JsonObject voc = array.add<JsonObject>();
  voc["type"] = "sensor";
  voc["name"] = "voc";
  // voc["displayName"] = "voc";
  voc["channel"] = CHN_VOC;
  voc["enable"] = true;
  voc["order"] = 5;
  voc["unit"] = "ppm";
  JsonObject vocSpec = voc["spec"].to<JsonObject>();
  vocSpec["format"] = "float";
  vocSpec["min"] = 0;
  vocSpec["max"] = 1000;
  vocSpec["step"] = 0.001;

  JsonObject eco2 = array.add<JsonObject>();
  eco2["type"] = "sensor";
  eco2["name"] = "eco2";
  // eco2["displayName"] = "eco2";
  eco2["channel"] = CHN_ECO2;
  eco2["enable"] = true;
  eco2["order"] = 6;
  eco2["unit"] = "ppm";
  JsonObject eco2Spec = eco2["spec"].to<JsonObject>();
  eco2Spec["format"] = "float";
  eco2Spec["min"] = 0;
  eco2Spec["max"] = 40000;
  eco2Spec["step"] = 1;

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["channel"] = ha::CHN_ONLINE;
  online["enable"] = true;
  online["order"] = 7;
  online["unit"] = "-";
  JsonObject onlineSpec = online["spec"].to<JsonObject>();
  onlineSpec["format"] = "bool";

  return root;
}
