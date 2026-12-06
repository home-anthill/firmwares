// include wifi library
#include <WiFi.h>
#include <WiFiClientSecure.h>
// include http library (also required to use 'WiFiClientSecure')
#include <HTTPClient.h>
// include MQTT library (https://pubsubclient.knolleary.net/api)
#include <PubSubClient.h>
// include the TimeAlarms library (https://www.arduino.cc/reference/en/libraries/timealarms/)
#include <TimeAlarms.h>
#include <math.h>

// must be the first, before any internal include
#include "config.h"
#include "secrets.h"

// include all local files
#include <HomeAnthillCore.h>
#include <HomeAnthillConfig.h>
#include "temp_sensor.h"
#include <HomeAnthillDisplay.h>
#include <HomeAnthillDisplayConfig.h>

#if SSL==true
WiFiClientSecure wifi_client;
#else
WiFiClient wifi_client;
#endif

char mac_address[18];

// private functions
void mqtt_callback(char* topic, uint8_t* payload, unsigned int length);
bool get_feature_uuid_by_name(char* featureUuid, size_t max_len, const char* name);
void read_and_send_temperature();
void send_online_status();
void alarms_init();
void alarms_enable();
void alarms_disable();
void init_sensors();
JsonDocument buildFeatures();

// alarms used to periodically read values from sensors
AlarmID_t alarm_temperature;
AlarmID_t alarm_online;

// device_uuid global variable
char saved_device_uuid[37];
// feature channels
constexpr char CHANNEL_MCP9601_TEMPERATURE[] = "mcp9601Temperature";
constexpr char CHANNEL_MCP9601_STATUS[] = "mcp9601Status";
// features array global variable
JsonDocument doc_features;
JsonArray saved_features = doc_features.to<JsonArray>();

bool get_feature_uuid_by_name(char* featureUuid, size_t max_len, const char* name) {
  for (int i = 0; i < saved_features.size(); i++) {
    JsonObject feature = saved_features[i];
    const char* uuidval = feature["uuid"];
    const char* nameval = feature["name"];
    if (uuidval == nullptr || nameval == nullptr) {
      continue;
    }
    if (strcmp(name, nameval) == 0) {
      strncpy(featureUuid, uuidval, max_len - 1);
      featureUuid[max_len - 1] = '\0';
      return true;
    }
  }
  featureUuid[0] = '\0';
  return false;
}

static bool temperature_fault_timing = false;
static unsigned long temperature_fault_started_at = 0;
static TempSensorError previous_temperature_error = TEMP_SENSOR_OK;
static bool temperature_status_pending = false;

void read_and_send_temperature() {
  const TempSensorReading reading = temp_get_temperature();
  const float value = reading.temperature;
  if (reading.error == TEMP_SENSOR_OK) {
    temperature_fault_timing = false;
  } else {
    const unsigned long now = millis();
    if (!temperature_fault_timing) {
      temperature_fault_timing = true;
      temperature_fault_started_at = now;
    }
    if (previous_temperature_error == TEMP_SENSOR_OK &&
        now - temperature_fault_started_at < TEMPERATURE_FAULT_CONFIRM_MS) {
      return;
    }
  }

  const TempSensorError error = reading.error;
  const bool status_changed = error != previous_temperature_error;
  if (status_changed && error != TEMP_SENSOR_OK) {
    const char* description = "Unknown";
    switch (error) {
      case TEMP_SENSOR_INIT_ERROR: description = "Init err."; break;
      case TEMP_SENSOR_OPEN_CIRCUIT: description = "Open / range"; break;
      case TEMP_SENSOR_SHORT_CIRCUIT: description = "Short circ."; break;
      case TEMP_SENSOR_OPEN_AND_SHORT: description = "Open + Short"; break;
      case TEMP_SENSOR_INVALID_READING: break;
      case TEMP_SENSOR_I2C_STATUS_ERROR: description = "I2C status"; break;
      case TEMP_SENSOR_I2C_TEMPERATURE_ERROR: description = "I2C temperature"; break;
      case TEMP_SENSOR_OK: break;
    }
    char error_code[18];
    snprintf(error_code, sizeof(error_code), "Error %d", static_cast<int>(error));
    ha::display_set_overlay(error_code, description);
  }

  Serial.printf("temperatureStatus: %d\n", static_cast<int>(error));
  feature_values_set("temperatureStatus", error);
  char status_feature_uuid[37];
  if (ha::get_feature_uuid_by_channel(saved_features, "temperatureStatus", CHANNEL_MCP9601_STATUS, status_feature_uuid, sizeof(status_feature_uuid))) {
    if (status_changed) {
      ha::mqtt_notify_value(saved_device_uuid, status_feature_uuid, "temperatureStatus", error, mqtt_config, false, "temperature-status");
    }
    if ((temperature_status_pending || status_changed) && error != TEMP_SENSOR_OK && mqtt_client.connected()) {
      // in case of a new error send it via mqtt as alarm
      ha::mqtt_notify_alarm(saved_device_uuid, status_feature_uuid, "temperatureStatus", "temperature-status", error, mqtt_config);
    }
  } else {
    Serial.println("temperatureStatus feature missing; re-register this device");
  }
  previous_temperature_error = error;
  temperature_status_pending = false;
  if (status_changed && error == TEMP_SENSOR_OK) {
    ha::display_clear_overlay();
  }
  if (error != TEMP_SENSOR_OK || !isfinite(value)) {
    return;
  }
  feature_values_set("temperature", value);
#if ONLINE_FEATURES_ENABLED
  char feature_uuid[37];
  if (ha::get_feature_uuid_by_channel(saved_features, "temperature", CHANNEL_MCP9601_TEMPERATURE, feature_uuid, sizeof(feature_uuid))) {
    ha::mqtt_notify_value(saved_device_uuid, feature_uuid, "temperature", value, mqtt_config);
  }
#endif
}

void send_online_status() {
  Serial.println("send_online_status - called");
  const char* feature_name = "online";
  feature_values_set(feature_name, 1);
  char feature_uuid[37];
  if (get_feature_uuid_by_name(feature_uuid, sizeof(feature_uuid), feature_name)) {
    ha::mqtt_notify_value(saved_device_uuid, feature_uuid, feature_name, 1, mqtt_config);
  } else {
    Serial.println("send_online_status - feature uuid not found for online");
  }
}

void publish_initial_values() {
  Serial.println("publish_initial_values - called");
  temperature_status_pending = true;
  read_and_send_temperature();
#if ONLINE_FEATURES_ENABLED
  send_online_status();
#endif
}

void alarms_init() {
  alarm_temperature = Alarm.timerRepeat(5, read_and_send_temperature);
  Alarm.disable(alarm_temperature);
#if ONLINE_FEATURES_ENABLED
  alarm_online = Alarm.timerRepeat(60, send_online_status);
  Alarm.disable(alarm_online);
#endif
}

void alarms_enable() {
  Alarm.enable(alarm_temperature);
#if ONLINE_FEATURES_ENABLED
  Alarm.enable(alarm_online);
#endif
}

void alarms_disable() {
  // A pause in sampling breaks an unconfirmed run of faulty readings.
  temperature_fault_timing = false;
  Alarm.disable(alarm_temperature);
#if ONLINE_FEATURES_ENABLED
  Alarm.disable(alarm_online);
#endif
}

void init_sensors() {
  temp_init_sensor();
}

void mqtt_callback(char* topic, uint8_t* payload, unsigned int length) {
  Serial.println("mqtt_callback - called");
  // not used for this sensor device
}

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  JsonObject temperature = array.add<JsonObject>();
  temperature["type"] = "sensor";
  temperature["name"] = "temperature";
  // temperature["displayName"] = "temperature";
  temperature["channel"] = CHANNEL_MCP9601_TEMPERATURE;
  temperature["enable"] = true;
  temperature["order"] = 1;
  temperature["unit"] = "°C";
  // Use the same probe limits for registration and reading validation.
  temperature["spec"]["format"] = "float";
  temperature["spec"]["min"] = THERMOCOUPLE_MIN_C;
  temperature["spec"]["max"] = THERMOCOUPLE_MAX_C;
  temperature["spec"]["step"] = 0.0625;

  JsonObject temperature_status = array.add<JsonObject>();
  temperature_status["type"] = "sensor";
  temperature_status["name"] = "temperatureStatus";
  // temperature_status["displayName"] = "temperatureStatus";
  temperature_status["channel"] = CHANNEL_MCP9601_STATUS;
  temperature_status["enable"] = true;
  temperature_status["order"] = 2;
  temperature_status["unit"] = "-";
  temperature_status["spec"]["format"] = "int";
  temperature_status["spec"]["min"] = 0;
  temperature_status["spec"]["max"] = 7;
  temperature_status["spec"]["step"] = 1;

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["enable"] = true;
  online["order"] = 3;
  online["unit"] = "-";
  online["spec"]["format"] = "bool";

  return root;
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("setup - starting...");
  ha::DisplayPolicy display_policy;
  display_policy.decimals_with_unit = 2;
  display_policy.visible = [](const FeatureValue& value) {
    return strcmp(value.name, "temperature") == 0;
  };
  ha::display_init(display_config, display_policy);

  // 0. configure hardware
  rgbLedWrite(BOARD_RGB_LED_PIN, 0, 0, 0);
  digitalWrite(BOARD_GREEN_LED_PIN, LOW);
  pinMode(BOARD_GREEN_LED_PIN, OUTPUT);
  digitalWrite(BOARD_YELLOW_LED_PIN, LOW);
  pinMode(BOARD_YELLOW_LED_PIN, OUTPUT);
  // set time to Saturday 00:00:00am Jan 1 2025
  setTime(0, 0, 0, 1, 1, 25);

#if ONLINE_FEATURES_ENABLED
// 1. prepare wifi_client
//    If SSL is enabled, add root ca to wifi_client to be used for secure connections
//    This root ca will be used by all network components like mqtt and htpp
#if SSL == true
  Serial.println("setup - running with SSL enabled");
  wifi_client.setCACert(ha::ca_cert);
#else
  Serial.println("setup - running WITHOUT SSL");
#endif

  // 2. init MQTT client
  //    init mqtt_client with wifi_client (previously configured)
  Serial.println("setup - init mqtt...");
  ha::mqtt_init(wifi_client, mqtt_callback, mqtt_config);

  // 3. connect to wifi
  Serial.println("setup - connect wifi...");
  ha::display_set_connectivity_status(false, false);
  ha::display_update();
  ha::wifi_connect(wifi_config, mac_address);
  ha::display_set_connectivity_status(true, false);
  ha::display_update();

  // 4. register to the server
  Serial.println("setup - registering this device...");
  JsonDocument features = buildFeatures();

  int result = ha::register_server(wifi_client, mac_address, features, registration_config, true);
  Serial.printf("setup - register returned result = %d\n", result);
  if (result != 0) {
    Serial.printf("setup - register error, returned result = %d\n", result);
    return;
  }

#endif

  // 5. instantiate alarms, but disable them
  Serial.println("setup - init alarms (still disabled)...");
  alarms_init();

#if ONLINE_FEATURES_ENABLED
  // 6. read device UUID from preferences
  //    if it's the first boot, it will be the same already stored in global variable 'saved_device_uuid',
  //    because already filled during the registration process.
  //    Otherwise, it reads the existing UUID form preferences,
  //    because registration won't return the UUID again.
  Serial.println("setup - getting saved UUID from preferences...");
  size_t uuid_len = storage_get_uuid(saved_device_uuid);
  Serial.printf("setup - saved_device_uuid = %s\n", saved_device_uuid);
  if (uuid_len != 37 || strlen(saved_device_uuid) == 0) {
    Serial.println("************* ERROR **************");
    Serial.println("setup - Cannot read saved UUID from Preferences");
    Serial.println("**********************************");
    return;
  }

  // 7. read features array from preferences
  //    if it's the first boot, it will be the same already stored in global variable 'saved_features',
  //    because already filled during the registration process.
  //    Otherwise, it reads the existing features array form preferences,
  //    because registration won't return the UUID again.
  Serial.println("setup - getting features array from preferences...");
  storage_get_features(saved_features);
  if (saved_features.size() == 0) {
    Serial.println("************* ERROR **************");
    Serial.println("setup - Cannot read saved features array from Preferences");
    Serial.println("**********************************");
    return;
  }
  ha::feature_values_init(saved_features, false);
#else
  // Local display values use the firmware specification, without registration.
  doc_features = buildFeatures();
  saved_features = doc_features.as<JsonArray>();
  ha::feature_values_init(saved_features, false);
  alarms_enable();
  Serial.println("setup - online features disabled; running locally for testing purposes");
#endif

  // 8. init sensors
  init_sensors();

  delay(1000);
}

void loop() {
#if ONLINE_FEATURES_ENABLED
  // if 'saved_device_uuid' is not defined, it's an unregistered device
  if (strlen(saved_device_uuid) == 0) {
    Serial.println("loop - saved_device_uuid NOT FOUND, cannot continue...");
    Alarm.delay(60000);
    return;
  }

  // if not connected to the wifi, try to reconnect
  if (ha::wifi_get_status() != WL_CONNECTED) {
    ha::display_set_connectivity_status(false, false);
    ha::display_update();
    alarms_disable();
    Serial.println("loop - WiFi connection lost!");
    ha::wifi_reconnect(wifi_config, mac_address);
    ha::display_set_connectivity_status(true, mqtt_client.connected());
  }

  // if not connected to mqtt server, try to reconnect
  if (!mqtt_client.connected()) {
    ha::display_set_connectivity_status(true, false);
    ha::display_update();
    Serial.println("loop - mqtt connecting...");
    ha::mqtt_connect(saved_device_uuid, mqtt_config);
    ha::display_set_connectivity_status(true, true);
    publish_initial_values();
    // starts alarms
    alarms_enable();
  }

  // Defense in depth: mqtt_client.loop() returns false if the connection is
  // broken (e.g. broker restarted). For sensors, publish failure already
  // triggers disconnect(), but that only fires at the next measurement tick (5 s).
  // Checking here catches stale connections via PINGREQ timeout (~15 s)
  // without waiting for the next publish.
  if (!mqtt_client.loop()) {
    Serial.println("loop - mqtt_client.loop() returned false, forcing disconnect to trigger reconnect");
    mqtt_client.disconnect();
    ha::display_set_connectivity_status(ha::wifi_get_status() == WL_CONNECTED, false);
    ha::display_update();
  }

#endif

  ha::display_update();
  Alarm.delay(100);
}
