#include "device_features.h"

#include <HomeAnthillCore.h>

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  JsonObject water_level = array.add<JsonObject>();
  water_level["type"] = "sensor";
  water_level["name"] = "level";
  // water_level["displayName"] = "level";
  water_level["channel"] = CHN_LEVEL;
  water_level["enable"] = true;
  water_level["order"] = 1;
  water_level["unit"] = "-";
  JsonObject water_level_spec = water_level["spec"].to<JsonObject>();
  water_level_spec["format"] = "bool";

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
