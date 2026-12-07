#include "device_features.h"

#include <HomeAnthillCore.h>

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  JsonObject ph = array.add<JsonObject>();
  ph["type"] = "sensor";
  ph["name"] = "ph";
  // ph["displayName"] = "ph";
  ph["channel"] = CHN_PH;
  ph["enable"] = true;
  ph["order"] = 1;
  ph["unit"] = "pH";
  JsonObject phSpec = ph["spec"].to<JsonObject>();
  phSpec["format"] = "float";
  phSpec["min"] = 0;
  phSpec["max"] = 14;
  phSpec["step"] = 0.01;

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["channel"] = ha::CHN_ONLINE;
  online["enable"] = true;
  online["order"] = 2;
  online["unit"] = "-";
  JsonObject onlineSpec = online["spec"].to<JsonObject>();
  onlineSpec["format"] = "bool";

  return root;
}
