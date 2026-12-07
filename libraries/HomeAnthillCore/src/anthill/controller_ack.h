#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <cmath>
#include <ctime>
#include <memory>
#include <new>

#include "feature_values.h"
#include "mqtt.h"
#include "signing.h"

namespace ha {

class ControllerAcknowledgment {
 public:
  static constexpr size_t maxValues = 4;
  using Apply = bool (*)(JsonArray, JsonArray, char*, size_t);

  void handle(const char* device, const char* mac, const char* model, JsonArray registered,
              const char* topic, const uint8_t* payload, size_t length, const char* key,
              Apply apply) {
    char expectedTopic[64];
    snprintf(expectedTopic, sizeof(expectedTopic), "devices/%s/values", device);
    if (strcmp(topic, expectedTopic) != 0 || length > 3900) {
      return;
    }
    JsonDocument request;
    if (deserializeJson(request, payload, length)) {
      return;
    }
    const char* id = request["commandId"];
    const char* batch = request["batch"];
    const char* signature = request["signature"];
    const long expires = request["expiresAt"] | 0L;
    const long now = time(nullptr);
    if (id == nullptr || strlen(id) != 36 || batch == nullptr || signature == nullptr ||
        strlen(signature) != 64 || now < 1000000000L || expires <= now || expires - now > 60) {
      return;
    }
    for (size_t i = 0; i < 36; ++i) {
      const char c = id[i];
      if ((i == 8 || i == 13 || i == 18 || i == 23) ? c != '-' :
          !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
        return;
      }
    }

    char prefix[128];
    snprintf(prefix, sizeof(prefix), "controller-command\n%s\n%s\n%ld\n", device, id, expires);
    const size_t signingSize = strlen(prefix) + strlen(batch) + 1;
    auto signedRequest = std::unique_ptr<char[]>(new (std::nothrow) char[signingSize]);
    if (!signedRequest) {
      return;
    }
    snprintf(signedRequest.get(), signingSize, "%s%s", prefix, batch);
    char expected[65];
    if (!hmac_sha256_hex(key, signedRequest.get(), expected)) {
      return;
    }
    unsigned char difference = 0;
    for (size_t i = 0; i < 64; ++i) {
      difference |= expected[i] ^ signature[i];
    }
    if (difference != 0) {
      return;
    }

    char replyTopic[96];
    snprintf(replyTopic, sizeof(replyTopic), "devices/%s/acks/%s", device, id);
    if (strcmp(lastID_, id) == 0) {
      mqtt_client.publish(replyTopic, lastReply_);
      return;
    }

    if (!claim(id, expires, now)) {
      return;
    }
    signedRequest.reset();
    JsonDocument entries;
    JsonDocument resultDoc;
    JsonObject result = resultDoc.to<JsonObject>();
    JsonArray applied = result["appliedValues"].to<JsonArray>();
    char message[128] = "Invalid controller settings";
    bool confirmed = false;
    if (!deserializeJson(entries, batch)) {
      JsonArray values = entries.as<JsonArray>();
      if (validate(values, registered, device, mac, model) && time(nullptr) < expires) {
        snprintf(message, sizeof(message), "Could not apply controller settings");
        confirmed = apply(values, registered, message, sizeof(message));
        if (confirmed) {
          for (JsonObject value : values) {
            const char* uuid = value["featureUuid"];
            const char* name = value["featureName"];
            const float actual = value["payload"]["value"];
            JsonObject entry = applied.add<JsonObject>();
            entry["featureUuid"] = uuid;
            entry["value"] = actual;
            feature_values_set_by_uuid(name, uuid, actual);
          }
        }
      }
    }
    result["status"] = confirmed ? "confirmed" : "rejected";
    result["message"] = message;

    char encoded[640];
    if (resultDoc.overflowed() || measureJson(resultDoc) >= sizeof(encoded)) {
      return;
    }
    serializeJson(resultDoc, encoded, sizeof(encoded));
    const long timestamp = time(nullptr);
    snprintf(prefix, sizeof(prefix), "controller-ack\n%s\n%s\n%ld\n", device, id, timestamp);
    char signedReply[sizeof(prefix) + sizeof(encoded)];
    snprintf(signedReply, sizeof(signedReply), "%s%s", prefix, encoded);
    if (!hmac_sha256_hex(key, signedReply, expected)) {
      return;
    }
    const int written = snprintf(lastReply_, sizeof(lastReply_),
        "{\"deviceUuid\":\"%s\",\"commandId\":\"%s\",\"timestamp\":%ld,\"result\":%s,\"signature\":\"%s\"}",
        device, id, timestamp, encoded, expected);
    if (written <= 0 || static_cast<size_t>(written) >= sizeof(lastReply_)) {
      lastID_[0] = '\0';
      return;
    }
    strcpy(lastID_, id);
    mqtt_client.publish(replyTopic, lastReply_);
  }

 private:
  char lastID_[37] = {};
  char lastReply_[896] = {};
  struct RecentCommand {
    char id[37];
    long expires;
  };
  RecentCommand recent_[16] = {};

  bool claim(const char* id, long expires, long now) {
    RecentCommand* free = nullptr;
    for (auto& command : recent_) {
      if (command.expires <= now) {
        if (free == nullptr) {
          free = &command;
        }
      } else if (strcmp(command.id, id) == 0) {
        return false;
      }
    }
    if (free == nullptr) {
      return false;
    }
    strcpy(free->id, id);
    free->expires = expires;
    return true;
  }

  static bool validate(JsonArray values, JsonArray registered, const char* device,
                       const char* mac, const char* model) {
    if (values.size() == 0 || values.size() > maxValues) {
      return false;
    }
    const char* seen[maxValues] = {};
    size_t index = 0;
    for (JsonObject entry : values) {
      const char* uuid = entry["featureUuid"];
      const char* name = entry["featureName"];
      if (uuid == nullptr || strlen(uuid) != 36 || name == nullptr || strcmp(name, "reboot") == 0 ||
          strcmp(entry["deviceUuid"] | "", device) != 0 || strcmp(entry["mac"] | "", mac) != 0 ||
          strcmp(entry["model"] | "", model) != 0) {
        return false;
      }
      for (size_t i = 0; i < index; ++i) {
        if (strcmp(seen[i], uuid) == 0) {
          return false;
        }
      }
      seen[index++] = uuid;

      JsonObject matched;
      for (JsonObject feature : registered) {
        if (strcmp(feature["uuid"] | "", uuid) == 0 && strcmp(feature["name"] | "", name) == 0 &&
            strcmp(feature["type"] | "", "controller") == 0 && (feature["enable"] | false)) {
          matched = feature;
          break;
        }
      }
      JsonVariant value = entry["payload"]["value"];
      if (matched.isNull() || !value.is<float>() || !std::isfinite(value.as<float>())) {
        return false;
      }
      const float number = value.as<float>();
      JsonObject spec = matched["spec"];
      const char* format = spec["format"] | "";
      if (strcmp(format, "bool") == 0) {
        if (number != 0 && number != 1) {
          return false;
        }
      } else if (strcmp(format, "list") == 0) {
        bool allowed = false;
        for (JsonObject option : spec["list"].as<JsonArray>()) {
          allowed |= number == option["value"].as<float>();
        }
        if (!allowed) {
          return false;
        }
      } else if (strcmp(format, "int") == 0 || strcmp(format, "float") == 0) {
        const float minimum = spec["min"];
        const float maximum = spec["max"];
        if (number < minimum || number > maximum ||
            (strcmp(format, "int") == 0 && number != truncf(number))) {
          return false;
        }
      } else {
        return false;
      }
    }
    return true;
  }
};

}  // namespace ha
