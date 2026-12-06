// include wifi library
#include <WiFi.h>
#include <WiFiClientSecure.h>
// include http library (also required to use 'WiFiClientSecure')
#include <HTTPClient.h>
// include MQTT library (https://pubsubclient.knolleary.net/api)
#include <PubSubClient.h>
// include the TimeAlarms library (https://www.arduino.cc/reference/en/libraries/timealarms/)
#include <TimeAlarms.h>

// must be the first, before any internal include
#include "config.h"
#include "secrets.h"

// include all local files
#include <HomeAnthillCore.h>
#include <HomeAnthillConfig.h>
#include "sen65_sensor.h"
#include <math.h>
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
void read_and_send_sen65_values();
void send_online_status();
void alarms_init();
void alarms_enable();
void alarms_disable();
void init_sensors();
JsonDocument buildFeatures();

// alarms used to periodically read values from sensors
AlarmID_t alarm_sen65;
AlarmID_t alarm_online;

// device_uuid global variable
char saved_device_uuid[37];
// feature channels
constexpr char CHANNEL_SEN65PM1[] = "sen65Pm1";
constexpr char CHANNEL_SEN65PM25[] = "sen65Pm25";
constexpr char CHANNEL_SEN65PM4[] = "sen65Pm4";
constexpr char CHANNEL_SEN65PM10[] = "sen65Pm10";
constexpr char CHANNEL_SEN65HUMIDITY[] = "sen65Humidity";
constexpr char CHANNEL_SEN65TEMPERATURE[] = "sen65Temperature";
constexpr char CHANNEL_SEN65VOC_INDEX[] = "sen65VocIndex";
constexpr char CHANNEL_SEN65NOX_INDEX[] = "sen65NoxIndex";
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

void read_and_send_sen65_values() {
  const Sen65Reading reading = sen65_read();
  const char* names[] = {"pm1", "pm25", "pm4", "pm10", "humidity", "temperature", "vocIndex", "noxIndex"};
  const char* channels[] = {CHANNEL_SEN65PM1, CHANNEL_SEN65PM25, CHANNEL_SEN65PM4, CHANNEL_SEN65PM10,
                            CHANNEL_SEN65HUMIDITY, CHANNEL_SEN65TEMPERATURE, CHANNEL_SEN65VOC_INDEX, CHANNEL_SEN65NOX_INDEX};
  const char* topic_names[] = {"pm1", "pm25", "pm4", "pm10", "humidity", "temperature", "voc-index", "nox-index"};
  const float values[] = {reading.pm1, reading.pm25, reading.pm4, reading.pm10,
                          reading.humidity, reading.temperature, reading.voc_index, reading.nox_index};
  for (size_t i = 0; i < 8; ++i) {
    if (!isfinite(values[i])) {
      Serial.printf("read_and_send_sen65_values - unavailable: %s\n", names[i]);
      continue;
    }
    feature_values_set(names[i], values[i]);
#if ONLINE_FEATURES_ENABLED
    char feature_uuid[37];
    if (ha::get_feature_uuid_by_channel(saved_features, names[i], channels[i], feature_uuid, sizeof(feature_uuid))) {
      ha::mqtt_notify_value(saved_device_uuid, feature_uuid, names[i], values[i],
                                 mqtt_config, false, topic_names[i]);
    } else {
      Serial.printf("read_and_send_sen65_values - feature uuid not found: %s\n", names[i]);
    }
#endif
  }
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
  read_and_send_sen65_values();
#if ONLINE_FEATURES_ENABLED
  send_online_status();
#endif
}

void alarms_init() {
  alarm_sen65 = Alarm.timerRepeat(30, read_and_send_sen65_values);
  Alarm.disable(alarm_sen65);
#if ONLINE_FEATURES_ENABLED
  alarm_online = Alarm.timerRepeat(60, send_online_status);
  Alarm.disable(alarm_online);
#endif
}

void alarms_enable() {
  Alarm.enable(alarm_sen65);
#if ONLINE_FEATURES_ENABLED
  Alarm.enable(alarm_online);
#endif
}

void alarms_disable() {
  Alarm.disable(alarm_sen65);
#if ONLINE_FEATURES_ENABLED
  Alarm.disable(alarm_online);
#endif
}

void init_sensors() {
  sen65_init_sensor();
}

void mqtt_callback(char* topic, uint8_t* payload, unsigned int length) {
  Serial.println("mqtt_callback - called");
  // not used for this sensor device
}

JsonDocument buildFeatures() {
  JsonDocument root;
  JsonArray array = root.to<JsonArray>();

  // SEN6x datasheet v1.0 (October 2026), sections 1.2-1.4: output ranges.
  // Section 4.8.6: steps reflect digital scaling, not measurement accuracy.
  // PM output extends to 6000 ug/m3; specified precision covers 0-1000 ug/m3.
  JsonObject pm1 = array.add<JsonObject>();
  pm1["type"] = "sensor";
  pm1["name"] = "pm1";
  // pm1["displayName"] = "pm1";
  pm1["channel"] = CHANNEL_SEN65PM1;
  pm1["enable"] = true;
  pm1["order"] = 1;
  pm1["unit"] = "µg/m³";
  JsonObject pm1Spec = pm1["spec"].to<JsonObject>();
  pm1Spec["format"] = "float";
  pm1Spec["min"] = 0;
  pm1Spec["max"] = 6000;
  pm1Spec["step"] = 0.1;

  JsonObject pm25 = array.add<JsonObject>();
  pm25["type"] = "sensor";
  pm25["name"] = "pm25";
  // pm25["displayName"] = "pm25";
  pm25["channel"] = CHANNEL_SEN65PM25;
  pm25["enable"] = true;
  pm25["order"] = 2;
  pm25["unit"] = "µg/m³";
  JsonObject pm25Spec = pm25["spec"].to<JsonObject>();
  pm25Spec["format"] = "float";
  pm25Spec["min"] = 0;
  pm25Spec["max"] = 6000;
  pm25Spec["step"] = 0.1;

  JsonObject pm4 = array.add<JsonObject>();
  pm4["type"] = "sensor";
  pm4["name"] = "pm4";
  // pm4["displayName"] = "pm4";
  pm4["channel"] = CHANNEL_SEN65PM4;
  pm4["enable"] = true;
  pm4["order"] = 3;
  pm4["unit"] = "µg/m³";
  JsonObject pm4Spec = pm4["spec"].to<JsonObject>();
  pm4Spec["format"] = "float";
  pm4Spec["min"] = 0;
  pm4Spec["max"] = 6000;
  pm4Spec["step"] = 0.1;

  JsonObject pm10 = array.add<JsonObject>();
  pm10["type"] = "sensor";
  pm10["name"] = "pm10";
  // pm10["displayName"] = "pm10";
  pm10["channel"] = CHANNEL_SEN65PM10;
  pm10["enable"] = true;
  pm10["order"] = 4;
  pm10["unit"] = "µg/m³";
  JsonObject pm10Spec = pm10["spec"].to<JsonObject>();
  pm10Spec["format"] = "float";
  pm10Spec["min"] = 0;
  pm10Spec["max"] = 6000;
  pm10Spec["step"] = 0.1;

  JsonObject temperature = array.add<JsonObject>();
  temperature["type"] = "sensor";
  temperature["name"] = "temperature";
  // temperature["displayName"] = "temperature";
  temperature["channel"] = CHANNEL_SEN65TEMPERATURE;
  temperature["enable"] = true;
  temperature["order"] = 5;
  temperature["unit"] = "°C";
  JsonObject temperatureSpec = temperature["spec"].to<JsonObject>();
  temperatureSpec["format"] = "float";
  temperatureSpec["min"] = -40;
  temperatureSpec["max"] = 80;
  temperatureSpec["step"] = 0.005;

  JsonObject humidity = array.add<JsonObject>();
  humidity["type"] = "sensor";
  humidity["name"] = "humidity";
  // humidity["displayName"] = "humidity";
  humidity["channel"] = CHANNEL_SEN65HUMIDITY;
  humidity["enable"] = true;
  humidity["order"] = 6;
  humidity["unit"] = "%";
  JsonObject humiditySpec = humidity["spec"].to<JsonObject>();
  humiditySpec["format"] = "float";
  humiditySpec["min"] = 0;
  humiditySpec["max"] = 100;
  humiditySpec["step"] = 0.01;

  JsonObject vocIndex = array.add<JsonObject>();
  vocIndex["type"] = "sensor";
  vocIndex["name"] = "vocIndex";
  // vocIndex["displayName"] = "vocIndex";
  vocIndex["channel"] = CHANNEL_SEN65VOC_INDEX;
  vocIndex["enable"] = true;
  vocIndex["order"] = 7;
  vocIndex["unit"] = "-";
  JsonObject vocIndexSpec = vocIndex["spec"].to<JsonObject>();
  vocIndexSpec["format"] = "float";
  vocIndexSpec["min"] = 1;
  vocIndexSpec["max"] = 500;
  vocIndexSpec["step"] = 0.1;

  JsonObject noxIndex = array.add<JsonObject>();
  noxIndex["type"] = "sensor";
  noxIndex["name"] = "noxIndex";
  // noxIndex["displayName"] = "noxIndex";
  noxIndex["channel"] = CHANNEL_SEN65NOX_INDEX;
  noxIndex["enable"] = true;
  noxIndex["order"] = 8;
  noxIndex["unit"] = "-";
  JsonObject noxIndexSpec = noxIndex["spec"].to<JsonObject>();
  noxIndexSpec["format"] = "float";
  noxIndexSpec["min"] = 1;
  noxIndexSpec["max"] = 500;
  noxIndexSpec["step"] = 0.1;

  JsonObject online = array.add<JsonObject>();
  online["type"] = "sensor";
  online["name"] = "online";
  online["enable"] = true;
  online["order"] = 9;
  online["unit"] = "-";
  online["spec"]["format"] = "bool";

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
  // triggers disconnect() at the next measurement tick (30 s).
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
