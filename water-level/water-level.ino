// include the WiFi library and HTTPClient
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
// include json library (https://github.com/bblanchon/ArduinoJson)
#include <ArduinoJson.h>
// include MQTT library
#include <PubSubClient.h>
// eeprom lib has been deprecated for esp32, the recommended way is to use Preferences
#include <Preferences.h>
// include the TimeAlarms library (https://www.arduino.cc/reference/en/libraries/timealarms/)
#include <TimeAlarms.h>

// must be the first, before any internal include
#include "config.h"
#include "secrets.h"

// include all local files
#include <HomeAnthillCore.h>
#include <HomeAnthillConfig.h>
#include "water_level_sensor.h"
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
void read_and_send_water_level_value();
void send_online_status();
void publish_initial_values();
void alarms_init();
void alarms_enable();
void alarms_disable();
void init_sensors();
JsonDocument buildFeatures();

// alarms used to periodically read values from sensors
AlarmID_t alarm_water_level;
AlarmID_t alarm_online;

bool previous_water_level = false;
#if ONLINE_FEATURES_ENABLED
bool water_level_published = false;
bool last_published_water_level = false;
#endif

// device_uuid global variable
char saved_device_uuid[37];
// feature channels
constexpr char CHANNEL_WATER_LEVEL[] = "waterLevel";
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

void read_and_send_water_level_value() {
#if ONLINE_FEATURES_ENABLED
  const bool previous_value = previous_water_level;
#endif
  const bool above_threshold = water_level_read();
  previous_water_level = above_threshold;
  feature_values_set("level", above_threshold);
#if ONLINE_FEATURES_ENABLED
  const bool publish_level = !water_level_published || last_published_water_level != above_threshold;
  const bool reached_threshold = !previous_value && above_threshold;
  if (!publish_level && !reached_threshold) {
    return;
  }
  char feature_uuid[37];
  if (ha::get_feature_uuid_by_channel(saved_features, "level", CHANNEL_WATER_LEVEL, feature_uuid, sizeof(feature_uuid))) {
    if (publish_level) {
      ha::mqtt_notify_value(saved_device_uuid, feature_uuid, "level", above_threshold, mqtt_config, true);
      if (mqtt_client.connected()) {
        water_level_published = true;
        last_published_water_level = above_threshold;
      }
    }
    if (reached_threshold) {
      ha::mqtt_notify_alarm(saved_device_uuid, feature_uuid, "level", "level", above_threshold,
                                 mqtt_config, true);
    }
  } else {
    Serial.println("read_and_send_water_level_value - feature uuid not found for level");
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
  read_and_send_water_level_value();
#if ONLINE_FEATURES_ENABLED
  send_online_status();
#endif
}

void alarms_init() {
  alarm_water_level = Alarm.timerRepeat(5, read_and_send_water_level_value);
  Alarm.disable(alarm_water_level);
#if ONLINE_FEATURES_ENABLED
  alarm_online = Alarm.timerRepeat(60, send_online_status);
  Alarm.disable(alarm_online);
#endif
}

void alarms_enable() {
  Alarm.enable(alarm_water_level);
#if ONLINE_FEATURES_ENABLED
  Alarm.enable(alarm_online);
#endif
}

void alarms_disable() {
  Alarm.disable(alarm_water_level);
#if ONLINE_FEATURES_ENABLED
  Alarm.disable(alarm_online);
#endif
}

void init_sensors() {
  water_level_init_sensor();
}

void mqtt_callback(char* topic, uint8_t* payload, unsigned int length) {
  Serial.println("mqtt_callback - called");
  // not used for this sensor device
}

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  JsonObject water_level = array.add<JsonObject>();
  water_level["type"] = "sensor";
  water_level["name"] = "level";
  // water_level["displayName"] = "level";
  water_level["channel"] = CHANNEL_WATER_LEVEL;
  water_level["enable"] = true;
  water_level["order"] = 1;
  water_level["unit"] = "-";
  JsonObject water_level_spec = water_level["spec"].to<JsonObject>();
  water_level_spec["format"] = "bool";

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["enable"] = true;
  online["order"] = 2;
  online["unit"] = "-";
  JsonObject onlineSpec = online["spec"].to<JsonObject>();
  onlineSpec["format"] = "bool";

  return root;
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("setup - starting...");
  ha::display_init(display_config);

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
  # if SSL==true
    Serial.println("setup - running with SSL enabled");
    wifi_client.setCACert(ha::ca_cert);
  # else 
    Serial.println("setup - running WITHOUT SSL");
  # endif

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
  ha::display_show_message("WiFi status", "Online");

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
    ha::display_show_message("WiFi status", "Online");
  }

  // if not connected to mqtt server, try to reconnect
  if (!mqtt_client.connected()) {
    ha::display_set_connectivity_status(true, false);
    ha::display_update();
    Serial.println("loop - mqtt connecting...");
    ha::mqtt_connect(saved_device_uuid, mqtt_config);
    ha::display_set_connectivity_status(true, true);
    ha::display_show_message("MQTT status", "Online");
    publish_initial_values();
    // starts alarms
    alarms_enable();
  }

  // Defense in depth: mqtt_client.loop() returns false if the connection is
  // broken (e.g. broker restarted). For sensors, publish failure already
  // triggers disconnect() when a publication is attempted.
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
