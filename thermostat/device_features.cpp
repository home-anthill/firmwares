#include "device_features.h"

#include <HomeAnthillCore.h>

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  JsonObject setpoint = array.add<JsonObject>();
  setpoint["type"] = "controller";
  setpoint["name"] = "setpoint";
  // setpoint["displayName"] = "setpoint";
  setpoint["channel"] = CHN_SETPOINT;
  setpoint["enable"] = true;
  setpoint["order"] = 1;
  setpoint["unit"] = "°C";
  JsonObject setpointSpec = setpoint["spec"].to<JsonObject>();
  setpointSpec["format"] = "float";
  setpointSpec["min"] = 10;
  setpointSpec["max"] = 35;
  setpointSpec["step"] = 0.5;

  JsonObject tolerance = array.add<JsonObject>();
  tolerance["type"] = "controller";
  tolerance["name"] = "tolerance";
  // tolerance["displayName"] = "tolerance";
  tolerance["channel"] = CHN_TOLERANCE;
  tolerance["enable"] = true;
  tolerance["order"] = 2;
  tolerance["unit"] = "°C";
  JsonObject toleranceSpec = tolerance["spec"].to<JsonObject>();
  toleranceSpec["format"] = "float";
  toleranceSpec["min"] = 0;
  toleranceSpec["max"] = 10;
  toleranceSpec["step"] = 0.5;

  JsonObject temperature = array.add<JsonObject>();
  temperature["type"] = "sensor";
  temperature["name"] = "temperature";
  // temperature["displayName"] = "temperature";
  temperature["channel"] = CHN_TEMP;
  temperature["enable"] = true;
  temperature["order"] = 3;
  temperature["unit"] = "°C";
  JsonObject temperatureSpec = temperature["spec"].to<JsonObject>();
  temperatureSpec["format"] = "float";
  temperatureSpec["min"] = -40;
  temperatureSpec["max"] = 200;
  temperatureSpec["step"] = 0.01;

  JsonObject mode = array.add<JsonObject>();
  mode["type"] = "sensor";
  mode["name"] = "mode";
  // mode["displayName"] = "mode";
  mode["channel"] = CHN_MODE;
  mode["enable"] = true;
  mode["order"] = 4;
  mode["unit"] = "-";
  JsonObject modeSpec = mode["spec"].to<JsonObject>();
  modeSpec["format"] = "float";
  modeSpec["min"] = -1.0; // fault
  modeSpec["max"] = 2.0;  // heating
  modeSpec["step"] = 1.0;

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["channel"] = ha::CHN_ONLINE;
  online["enable"] = true;
  online["order"] = 5;
  online["unit"] = "-";
  JsonObject onlineSpec = online["spec"].to<JsonObject>();
  onlineSpec["format"] = "bool";

  return root;
}
