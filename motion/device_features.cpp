#include "device_features.h"

#include <HomeAnthillCore.h>

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  JsonObject motion = array.add<JsonObject>();
  motion["type"] = "sensor";
  motion["name"] = "motion";
  // motion["displayName"] = "motion";
  motion["channel"] = CHN_MOTION;
  motion["enable"] = true;
  motion["order"] = 1;
  motion["unit"] = "-";
  JsonObject motionSpec = motion["spec"].to<JsonObject>();
  motionSpec["format"] = "bool";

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
