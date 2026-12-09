#include "device_features.h"

#include <HomeAnthillCore.h>

#ifndef SEND_LG
#define SEND_LG 1
#endif
#include <ir_LG.h>

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  JsonObject on = array.add<JsonObject>();
  on["type"] = "controller";
  on["name"] = "on";
  // on["displayName"] = "on";
  on["channel"] = CHN_ON;
  on["enable"] = true;
  on["order"] = 1;
  on["unit"] = "-";
  JsonObject onSpec = on["spec"].to<JsonObject>();
  onSpec["format"] = "bool";
  
  JsonObject setpoint = array.add<JsonObject>();
  setpoint["type"] = "controller";
  setpoint["name"] = "setpoint";
  // setpoint["displayName"] = "setpoint";
  setpoint["channel"] = CHN_SETPOINT;
  setpoint["enable"] = true;
  setpoint["order"] = 2;
  setpoint["unit"] = "°C";
  JsonObject setpointSpec = setpoint["spec"].to<JsonObject>();
  setpointSpec["format"] = "int";
  setpointSpec["min"] = 16;
  setpointSpec["max"] = 30;
  setpointSpec["step"] = 1;

  JsonObject mode = array.add<JsonObject>();
  mode["type"] = "controller";
  mode["name"] = "mode";
  // mode["displayName"] = "mode";
  mode["channel"] = CHN_MODE;
  mode["enable"] = true;
  mode["order"] = 3;
  mode["unit"] = "-";
  JsonObject modeSpec = mode["spec"].to<JsonObject>();
  modeSpec["format"] = "list";
  JsonArray modeList = modeSpec["list"].to<JsonArray>();
  JsonObject modeItem0 = modeList.add<JsonObject>();
  modeItem0["value"] = kLgAcCool;
  modeItem0["text"] = "Cool";
  JsonObject modeItem1 = modeList.add<JsonObject>();
  modeItem1["value"] = kLgAcDry;
  modeItem1["text"] = "Dry";
  JsonObject modeItem2 = modeList.add<JsonObject>();
  modeItem2["value"] = kLgAcFan;
  modeItem2["text"] = "Fan";
  JsonObject modeItem3 = modeList.add<JsonObject>();
  modeItem3["value"] = kLgAcAuto;
  modeItem3["text"] = "Auto";
  JsonObject modeItem4 = modeList.add<JsonObject>();
  modeItem4["value"] = kLgAcHeat;
  modeItem4["text"] = "Heat";

  JsonObject fanSpeed = array.add<JsonObject>();
  fanSpeed["type"] = "controller";
  fanSpeed["name"] = "fanSpeed";
  // fanSpeed["displayName"] = "fanSpeed";
  fanSpeed["channel"] = CHN_FAN_SPEED;
  fanSpeed["enable"] = true;
  fanSpeed["order"] = 4;
  fanSpeed["unit"] = "-";
  JsonObject fanSpeedSpec = fanSpeed["spec"].to<JsonObject>();
  fanSpeedSpec["format"] = "list";
  JsonArray fanSpeedList = fanSpeedSpec["list"].to<JsonArray>();
  JsonObject fanSpeedItem0 = fanSpeedList.add<JsonObject>();
  fanSpeedItem0["value"] = kLgAcFanHigh;
  fanSpeedItem0["text"] = "Max";
  JsonObject fanSpeedItem1 = fanSpeedList.add<JsonObject>();
  fanSpeedItem1["value"] = kLgAcFanMedium;
  fanSpeedItem1["text"] = "Med";
  JsonObject fanSpeedItem2 = fanSpeedList.add<JsonObject>();
  fanSpeedItem2["value"] = kLgAcFanLowest;
  fanSpeedItem2["text"] = "Min";
  JsonObject fanSpeedItem3 = fanSpeedList.add<JsonObject>();
  fanSpeedItem3["value"] = kLgAcFanAuto;
  fanSpeedItem3["text"] = "Auto";

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["channel"] = ha::CHN_ONLINE;
  online["enable"] = true;
  online["order"] = 5;
  online["unit"] = "-";
  JsonObject onlineSpec = online["spec"].to<JsonObject>();
  onlineSpec["format"] = "bool";

  JsonObject reboot = array.add<JsonObject>();
  reboot["type"] = "controller";
  reboot["name"] = CHN_REBOOT;
  reboot["channel"] = CHN_REBOOT;
  // Keep the command out of the generic controller controls.
  reboot["enable"] = false;
  reboot["order"] = 6;
  reboot["unit"] = "-";
  reboot["spec"].to<JsonObject>()["format"] = "bool";

  return root;
}
