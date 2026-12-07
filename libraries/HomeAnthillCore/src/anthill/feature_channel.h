#pragma once

#include <ArduinoJson.h>
#include <cstring>

namespace ha {
  constexpr char CHN_ONLINE[] = "online";

  inline const char* get_controller_channel_by_uuid(JsonArray features, const char* name, const char* uuid) {
    JsonObject match;
    for (JsonObject feature : features) {
      const char* saved_uuid = feature["uuid"];
      const char* saved_name = feature["name"];
      const char* type = feature["type"];
      if (saved_uuid == nullptr || saved_name == nullptr || type == nullptr ||
          std::strcmp(saved_uuid, uuid) != 0 || std::strcmp(saved_name, name) != 0 ||
          std::strcmp(type, "controller") != 0) {
        continue;
      }
      if (!match.isNull()) {
        return nullptr;
      }
      match = feature;
    }
    const char* channel = match["channel"];
    return channel != nullptr && channel[0] != '\0' ? channel : nullptr;
  }

  inline bool get_feature_uuid_by_channel(JsonArray features, const char* name, const char* channel, char* uuid, size_t capacity) {
    if (capacity == 0) {
      return false;
    }
    uuid[0] = '\0';

    JsonObject match;
    for (JsonObject feature : features) {
      const char* saved_name = feature["name"];
      if (saved_name == nullptr || std::strcmp(saved_name, name) != 0) {
        continue;
      }

      const char* saved_channel = feature["channel"];
      if (saved_channel != nullptr && std::strcmp(saved_channel, channel) == 0) {
        if (!match.isNull()) {
          return false;
        }
        match = feature;
      }
    }

    const char* saved_uuid = match["uuid"];
    if (saved_uuid == nullptr || saved_uuid[0] == '\0' || std::strlen(saved_uuid) >= capacity) {
      return false;
    }
    std::strcpy(uuid, saved_uuid);
    return true;
  }
}
