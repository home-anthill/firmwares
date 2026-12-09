#include <HomeAnthillCore.h>
// include Arduino library to use Arduino function in cpp files
#include <Arduino.h>
// include json library (https://github.com/bblanchon/ArduinoJson)
#include <ArduinoJson.h>
// include ctime to check whether a signed MQTT command’s timestamp is within the allowed window
#include <ctime>

// include libraries
// - IRremoteESP8266: https://github.com/crankyoldgit/IRremoteESP8266
#ifndef SEND_LG
#define SEND_LG 1
#endif
#include <IRac.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
// Import the specific implementation to use LG protocol to control LG ACs
#include <ir_LG.h>

#include "config.h"
#include "secrets.h"
#include "device_features.h"
#include "ir_lg_controller.h"

// private functions
void ir_send_signal();
static uint32_t last_command_frame;

static const long COMMAND_MAX_SKEW_SECS = 300;
static const size_t HMAC_SHA256_HEX_LEN = 64;
static const size_t COMMAND_NONCE_HEX_LEN = 32;
static const size_t RECENT_COMMAND_NONCE_COUNT = 32;

struct CommandNonceEntry {
  char nonce[COMMAND_NONCE_HEX_LEN + 1];
  long accepted_at;
  bool used;
};

static CommandNonceEntry recent_command_nonces[RECENT_COMMAND_NONCE_COUNT] = {};

#if defined(HOME_ANTHILL_HOST_TEST)
void reset_command_nonce_cache_for_test() {
  memset(recent_command_nonces, 0, sizeof(recent_command_nonces));
}
#endif

static bool claim_command_nonce(const char* nonce) {
  if (nonce == nullptr || strlen(nonce) != COMMAND_NONCE_HEX_LEN) {
    return false;
  }

  long now = static_cast<long>(time(nullptr));
  if (now <= 0) {
    return false;
  }

  int free_index = -1;
  int oldest_index = 0;
  long oldest_accepted_at = now;
  for (size_t i = 0; i < RECENT_COMMAND_NONCE_COUNT; i++) {
    CommandNonceEntry& entry = recent_command_nonces[i];
    if (entry.used && labs(now - entry.accepted_at) > COMMAND_MAX_SKEW_SECS) {
      entry.used = false;
      entry.nonce[0] = '\0';
    }
    if (entry.used && strcmp(entry.nonce, nonce) == 0) {
      return false;
    }
    if (!entry.used && free_index < 0) {
      free_index = static_cast<int>(i);
    }
    if (entry.used && entry.accepted_at <= oldest_accepted_at) {
      oldest_accepted_at = entry.accepted_at;
      oldest_index = static_cast<int>(i);
    }
  }

  int claim_index = free_index >= 0 ? free_index : oldest_index;
  strncpy(recent_command_nonces[claim_index].nonce, nonce, COMMAND_NONCE_HEX_LEN + 1);
  recent_command_nonces[claim_index].nonce[COMMAND_NONCE_HEX_LEN] = '\0';
  recent_command_nonces[claim_index].accepted_at = now;
  recent_command_nonces[claim_index].used = true;
  return true;
}

static bool signature_equals(const char* expected, const char* actual) {
  if (expected == nullptr || actual == nullptr ||
      strlen(expected) != HMAC_SHA256_HEX_LEN ||
      strlen(actual) != HMAC_SHA256_HEX_LEN) {
    return false;
  }
  uint8_t diff = 0;
  for (size_t i = 0; i < HMAC_SHA256_HEX_LEN; i++) {
    diff |= static_cast<uint8_t>(expected[i] ^ actual[i]);
  }
  return diff == 0;
}

static bool verify_command_signature(JsonObject mqttFeature) {
  const char* deviceUuidval  = mqttFeature["deviceUuid"];
  const char* macval         = mqttFeature["mac"];
  const char* modelval       = mqttFeature["model"];
  const char* featureUuidval = mqttFeature["featureUuid"];
  const char* featureNameval = mqttFeature["featureName"];
  const char* nonceval       = mqttFeature["nonce"];
  const char* signatureval   = mqttFeature["signature"];
  long timestampval          = mqttFeature["timestamp"] | 0L;
  JsonObject payloadObj      = mqttFeature["payload"];

  if (deviceUuidval == nullptr || macval == nullptr || modelval == nullptr ||
      featureUuidval == nullptr || featureNameval == nullptr ||
      nonceval == nullptr || signatureval == nullptr ||
      timestampval <= 0 || payloadObj.isNull()) {
    Serial.println("ir_send_command - skipping entry with missing signed command field");
    return false;
  }

  long now = static_cast<long>(time(nullptr));
  if (now <= 0 || labs(now - timestampval) > COMMAND_MAX_SKEW_SECS) {
    Serial.println("ir_send_command - command timestamp outside allowed window");
    return false;
  }

  char payload_json[96];
  serializeJson(payloadObj, payload_json, sizeof(payload_json));
  char signed_payload[512];
  snprintf(signed_payload, sizeof(signed_payload), "%s\n%s\n%s\n%s\n%s\n%ld\n%s\n%s",
           deviceUuidval, macval, modelval, featureUuidval, featureNameval,
           timestampval, nonceval, payload_json);
  char expected_signature[65];
  if (!ha::hmac_sha256_hex(API_TOKEN, signed_payload, expected_signature)) {
    Serial.println("ir_send_command - failed to verify command signature");
    return false;
  }
  if (!signature_equals(expected_signature, signatureval)) {
    Serial.println("ir_send_command - command signature mismatch");
    return false;
  }
  return true;
}

// ------------------------------------------------------
// ------------------ LG protocol -----------------------
// Temoerature ranges
#define TEMP_MIN kLgAcMinTemp // forced to 16
#define TEMP_MAX kLgAcMaxTemp // forced to 30
 
 // Create a A/C object using GPIO to sending messages with
IRLgAc ac(IR_SEND_PIN);
// ------------------------------------------------------
// ------------------------------------------------------

void ir_init() {
  // set model version
  // based on your remote controller
  ac.setModel(lg_ac_remote_model_t::AKB74955603);

  ac.calibrate();
  delay(1000);
  // Start AC
  ac.begin();
}

static bool apply_ir_command(const char* saved_device_uuid, const char* saved_mac_address,
                             JsonArray saved_features, char* topic, JsonArray mqttFeatures, bool tracked) {
  bool power_off = false;
  for (size_t i = 0; i < mqttFeatures.size(); i++) {
    JsonObject mqttFeature = mqttFeatures[i];
    const char* deviceUuidval  = mqttFeature["deviceUuid"];
    const char* macval         = mqttFeature["mac"];
    const char* modelval       = mqttFeature["model"];
    const char* featureUuidval = mqttFeature["featureUuid"];
    const char* featureNameval = mqttFeature["featureName"];
    const char* nonceval       = mqttFeature["nonce"];
    JsonObject payloadObj      = mqttFeature["payload"];
    float valueval             = payloadObj["value"];

    // Validate required fields before use
    if (deviceUuidval == nullptr || macval == nullptr || modelval == nullptr ||
        featureUuidval == nullptr || featureNameval == nullptr || payloadObj.isNull()) {
      Serial.println("ir_send_command - skipping entry with null required field");
      if (tracked) return false;
      continue;
    }
    if (!tracked && !verify_command_signature(mqttFeature)) {
      return false;
    }
    if (strcmp(modelval, MODEL) != 0) {
      Serial.println("ir_send_command - model mismatch, ignoring command");
      return false;
    }
    if (strcmp(deviceUuidval, saved_device_uuid) != 0 ||
        strcmp(macval, saved_mac_address) != 0) {
      Serial.println("ir_send_command - device identity mismatch, ignoring command");
      return false;
    }
    const char* channel = ha::get_controller_channel_by_uuid(saved_features, featureNameval, featureUuidval);
    if (channel == nullptr || !(strcmp(channel, CHN_ON) == 0 || strcmp(channel, CHN_SETPOINT) == 0 ||
          strcmp(channel, CHN_MODE) == 0 || strcmp(channel, CHN_FAN_SPEED) == 0 ||
          strcmp(channel, CHN_REBOOT) == 0)) {
      Serial.println("Command has no supported controller channel");
      return false;
    }
    if (!tracked && !claim_command_nonce(nonceval)) {
      Serial.println("ir_send_command - replayed command nonce, ignoring command");
      return false;
    }

    Serial.printf("ir_send_command - deviceUuidval: %s\n", deviceUuidval ? deviceUuidval : "(null)");
    Serial.printf("ir_send_command - macval: %s\n", macval ? macval : "(null)");
    Serial.printf("ir_send_command - modelval: %s\n", modelval);
    Serial.printf("ir_send_command - featureUuidval: %s\n", featureUuidval ? featureUuidval : "(null)");
    Serial.printf("ir_send_command - featureNameval: %s\n", featureNameval);
    Serial.printf("ir_send_command - valueval: %.2f\n", valueval);

    int cmd = (int)roundf(valueval);

    if (strcmp(channel, CHN_ON) == 0) {
      if (cmd == 1) {
        Serial.println("ir_send_command - setting On");
        ac.on();
      } else if (cmd == 0) {
        Serial.println("ir_send_command - setting Off");
        if (tracked) {
          power_off = true;
          continue;
        }
        ac.off();
        // because OFF is a special fixed command, and you cannot set any other parameters
        ir_send_signal();
        return true;
      }
    }
    if (strcmp(channel, CHN_SETPOINT) == 0) {
      if (valueval < TEMP_MIN || valueval > TEMP_MAX) {
        Serial.printf("ir_send_command - skipping setpoint: out of range (%.2f, must be %d-%d)\n", valueval, TEMP_MIN, TEMP_MAX);
        continue;
      }
      Serial.println("ir_send_command - setting temperature");
      ac.setTemp(valueval);
    }
    if (strcmp(channel, CHN_MODE) == 0) {
      switch (cmd) {
        case kLgAcCool: Serial.println("ir_send_command - setting mode to Cool"); ac.setMode(kLgAcCool); break;
        case kLgAcDry:  Serial.println("ir_send_command - setting mode to Dry");  ac.setMode(kLgAcDry);  break;
        case kLgAcFan:  Serial.println("ir_send_command - setting mode to Fan");  ac.setMode(kLgAcFan);  break;
        case kLgAcAuto: Serial.println("ir_send_command - setting mode to Auto"); ac.setMode(kLgAcAuto); break;
        case kLgAcHeat: Serial.println("ir_send_command - setting mode to Heat"); ac.setMode(kLgAcHeat); break;
        default: Serial.println("ir_send_command - cannot set mode. Unsupported value!"); break;
      }
    }
    if (strcmp(channel, CHN_FAN_SPEED) == 0) {
      switch (cmd) {
        case kLgAcFanHigh:   Serial.println("ir_send_command - setting fan speed to Max");  ac.setFan(kLgAcFanHigh);   break;
        case kLgAcFanMedium: Serial.println("ir_send_command - setting fan speed to Med");  ac.setFan(kLgAcFanMedium); break;
        case kLgAcFanLowest: Serial.println("ir_send_command - setting fan speed to Min");  ac.setFan(kLgAcFanLowest); break;
        case kLgAcFanAuto:   Serial.println("ir_send_command - setting fan speed to Auto"); ac.setFan(kLgAcFanAuto);   break;
        default: Serial.println("ir_send_command - cannot set fan speed. Unsupported fan value!"); break;
      }
    }
    if (strcmp(channel, CHN_REBOOT) == 0) {
      char expected_topic[64];
      snprintf(expected_topic, sizeof(expected_topic), "devices/%s/values", saved_device_uuid);
      if (strcmp(featureNameval, CHN_REBOOT) == 0 && mqttFeatures.size() == 1 &&
          topic != nullptr && strcmp(topic, expected_topic) == 0 && payloadObj.size() == 1 &&
          payloadObj["reboot"].is<bool>() && payloadObj["reboot"].as<bool>()) {
        Serial.println("ir_send_signal - rebooting...");
        ESP.restart();
      }
      return false;
    }
  }
  if (power_off) {
    ac.off();
  }
  ir_send_signal();
  return true;
}

void ir_send_command(const char* saved_device_uuid,
                     const char* saved_mac_address, JsonArray saved_features,
                     char* topic, uint8_t* payload, unsigned int length) {
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, payload, length);
  if (error) {
    Serial.print("ir_send_command - deserializeJson() failed: ");
    Serial.println(error.f_str());
    return;
  }

  apply_ir_command(saved_device_uuid, saved_mac_address, saved_features, topic, doc.as<JsonArray>(), false);
}

bool apply_tracked_ir_command(JsonArray values, JsonArray features, char* message, size_t capacity) {
  JsonObject first = values[0];
  if (!apply_ir_command(first["deviceUuid"], first["mac"], features, nullptr, values, true)) {
    return false;
  }
  for (JsonObject value : values) {
    const char* channel = ha::get_controller_channel_by_uuid(features, value["featureName"], value["featureUuid"]);
    JsonVariant applied = value["payload"]["value"];
    if (strcmp(channel, CHN_ON) == 0) {
      applied.set(ac.getPower() ? 1 : 0);
    } else if (strcmp(channel, CHN_MODE) == 0) {
      applied.set(ac.getMode());
    } else if (strcmp(channel, CHN_FAN_SPEED) == 0) {
      applied.set(ac.getFan());
    }
  }
  snprintf(message, capacity, "IR frame sent: 0x%lX", static_cast<unsigned long>(last_command_frame));
  return true;
}


void ir_send_signal() {
  static unsigned long send_count = 0;
  const bool power_on = ac.getPower();
  const uint32_t frame = power_on ? ac.getRaw() : kLgAcOffCommand;

  Serial.printf("\nIR TX #%lu | uptime %lu ms\n", ++send_count, millis());
  Serial.printf("  Protocol: LG2 | Bits: %u | Data: 0x%lX\n",
                static_cast<unsigned int>(kLgBits),
                static_cast<unsigned long>(frame));
  Serial.printf("  AC: %s\n", power_on ? ac.toString().c_str() : "Power: Off");

  last_command_frame = frame;
  ac.send();
}
