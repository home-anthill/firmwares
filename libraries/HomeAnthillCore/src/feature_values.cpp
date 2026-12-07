#include "anthill/feature_values.h"

#include <limits.h>
#include <string.h>

FeatureValue feature_values[FEATURE_VALUES_MAX_COUNT];
size_t feature_values_len = 0;

static bool feature_is_displayable(JsonObject feature) {
  const char* name = feature["name"];
  return name != nullptr && strlen(name) > 0 && strcmp(name, "online") != 0;
}

static bool feature_is_sensor(JsonObject feature) {
  const char* type = feature["type"];
  return type != nullptr && strcmp(type, "sensor") == 0;
}

static bool feature_is_controller(JsonObject feature) {
  const char* type = feature["type"];
  return type != nullptr && strcmp(type, "controller") == 0;
}

static bool feature_default_value(JsonObject feature, float* value) {
  if (value == nullptr) {
    return false;
  }

  JsonObject spec = feature["spec"];
  if (spec.isNull()) {
    return false;
  }

  const char* format = spec["format"];
  if (format == nullptr) {
    return false;
  }

  if (strcmp(format, "bool") == 0) {
    *value = 0.0f;
    return true;
  }

  if (strcmp(format, "int") == 0) {
    JsonVariant min_value = spec["min"];
    if (!min_value.isNull()) {
      *value = min_value.as<float>();
      return true;
    }
    *value = 0.0f;
    return true;
  }

  if (strcmp(format, "list") == 0) {
    JsonArray list = spec["list"];
    if (list.isNull() || list.size() == 0) {
      return false;
    }
    JsonVariant first_value = list[0]["value"];
    if (first_value.isNull()) {
      return false;
    }
    *value = first_value.as<float>();
    return true;
  }

  return false;
}

static void copy_feature_text(char* destination, size_t capacity, const char* source) {
  if (source != nullptr) {
    strncpy(destination, source, capacity - 1);
    destination[capacity - 1] = '\0';
  }
}

static void feature_values_add(JsonObject feature, bool controller_defaults) {
  if (feature_values_len >= FEATURE_VALUES_MAX_COUNT || !feature_is_displayable(feature)) {
    return;
  }

  FeatureValue* value = &feature_values[feature_values_len];
  copy_feature_text(value->name, sizeof(value->name), feature["name"]);
  copy_feature_text(value->unit, sizeof(value->unit), feature["unit"]);
  copy_feature_text(value->channel, sizeof(value->channel), feature["channel"]);
  copy_feature_text(value->display_name, sizeof(value->display_name), feature["displayName"]);
  copy_feature_text(value->uuid, sizeof(value->uuid), feature["uuid"]);
  // ArduinoJson overloads | on JSON values to mean "use this default".
  // Here, if the field is missing or can’t be read as an integer, returns INT_MAX.
  value->order = feature["order"] | INT_MAX; 

  value->value = 0;
  value->has_value = false;
  if (controller_defaults && feature_is_controller(feature)) {
    value->has_value = feature_default_value(feature, &value->value);
  }
  feature_values_len++;
}

void feature_values_clear() {
  memset(feature_values, 0, sizeof(feature_values));
  feature_values_len = 0;
}

void ha::feature_values_init(JsonArray features, bool controller_defaults) {
  feature_values_clear();

  for (JsonObject feature : features) {
    if (feature_is_sensor(feature)) {
      feature_values_add(feature, controller_defaults);
    }
  }

  for (JsonObject feature : features) {
    if (!feature_is_sensor(feature)) {
      feature_values_add(feature, controller_defaults);
    }
  }

  // 1. Sort by 'order' field.
  //    Keep the existing sensors first and controllers second for entries without an explicit order.
  for (size_t i = 1; i < feature_values_len; ++i) {
    const FeatureValue entry = feature_values[i];
    size_t position = i;
    while (position > 0 && feature_values[position - 1].order > entry.order) {
      feature_values[position] = feature_values[position - 1];
      --position;
    }
    feature_values[position] = entry;
  }
  // 2. Use the channel as a title for repeated names
  for (size_t i = 0; i < feature_values_len; ++i) {
    FeatureValue& entry = feature_values[i];
    // Skip entries that don't have a channel or already have a display name that is different from the name
    if (entry.channel[0] == '\0' ||
        (entry.display_name[0] != '\0' &&strcmp(entry.display_name, entry.name) != 0)) {
      continue;
    }
    // Search for other entries with the same name but different index.
    // It copies the channel into the cached display_name and stops searching.
    // A 'displayName' equal to 'name' is treated like a missing distinct label and the channel is used instead.
    for (size_t j = 0; j < feature_values_len; ++j) {
      if (i != j && strcmp(feature_values[j].name, entry.name) == 0) {
        copy_feature_text(entry.display_name, sizeof(entry.display_name), entry.channel);
        break;
      }
    }
  }
}

size_t feature_values_count() {
  return feature_values_len;
}

// Seach for a matching feature value by name, channel, and uuid, and set its value if found
static bool set_matching_feature_value(const char* name, const char* channel, const char* uuid, float new_value) {
  if (name == nullptr) {
    return false;
  }

  FeatureValue* match = nullptr;
  for (size_t i = 0; i < feature_values_len; ++i) {
    FeatureValue& entry = feature_values[i];
    if (strcmp(entry.name, name) != 0 ||
        (channel != nullptr && strcmp(entry.channel, channel) != 0) ||
        (uuid != nullptr && strcmp(entry.uuid, uuid) != 0)) {
      continue;
    }
    if (match != nullptr) {
      return false;
    }
    match = &entry;
  }

  if (match == nullptr) {
    return false;
  }
  match->value = new_value;
  match->has_value = true;
  return true;
}

// Set the value of a feature by name
bool feature_values_set(const char* name, float value) {
  return set_matching_feature_value(name, nullptr, nullptr, value);
}

// Set the value of a feature by name and channel
bool feature_values_set(const char* name, const char* channel, float value) {
  return channel != nullptr && channel[0] != '\0' &&
         set_matching_feature_value(name, channel, nullptr, value);
}

// Set the value of a feature by name and uuid
bool feature_values_set_by_uuid(const char* name, const char* uuid, float value) {
  return uuid != nullptr && uuid[0] != '\0' &&
         set_matching_feature_value(name, nullptr, uuid, value);
}

// Get a feature value by index
bool feature_values_get(size_t index, FeatureValue* value) {
  if (value == nullptr || index >= feature_values_len) {
    return false;
  }

  *value = feature_values[index];
  return true;
}
