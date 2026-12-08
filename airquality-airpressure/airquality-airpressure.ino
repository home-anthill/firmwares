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
#include "device_features.h"

// HomeAnthill libraries
#include <HomeAnthillCore.h>
#include <HomeAnthillConfig.h>
#include <HomeAnthillDisplay.h>
#include <HomeAnthillDisplayConfig.h>

// Device-specific headers
#include "barometer_sensor.h"
#include "co2_sensor.h"
#include "display_policy.h"

#if SSL==true
WiFiClientSecure wifi_client;
#else
WiFiClient wifi_client;
#endif

char mac_address[18];

// private functions
void mqtt_callback(char* topic, uint8_t* payload, unsigned int length);
void read_and_send_barometer_value();
void read_and_send_co2_value();
void send_online_status();
void publish_initial_values();
void alarms_init();
void alarms_enable();
void alarms_disable();
void init_sensors();

// alarms used to periodically read values from sensors
AlarmID_t alarm_barometer;
AlarmID_t alarm_co2;
AlarmID_t alarm_online;

// device_uuid global variable
char saved_device_uuid[37];
// features array global variable
JsonDocument doc_features;
JsonArray saved_features = doc_features.to<JsonArray>();

void read_and_send_barometer_value() {
  Serial.println("read_and_send_barometer_value - called");
  const BarometerReading reading = barometer_read();
  float altitude = reading.altitude;
  if (!isnan(altitude)) {
    Serial.printf("read_and_send_barometer_value - altitude: %.2f m\n", altitude);
    const char* feature_name = "altitude";
    feature_values_set(feature_name, CHN_ALTITUDE, altitude);
#if ONLINE_FEATURES_ENABLED
    char altitude_feature_uuid[37];
    if (ha::get_feature_uuid_by_channel(saved_features, feature_name, CHN_ALTITUDE, altitude_feature_uuid, sizeof(altitude_feature_uuid))) {
      ha::mqtt_notify_value(saved_device_uuid, altitude_feature_uuid, feature_name, altitude, mqtt_config);
    } else {
      Serial.println("read_and_send_barometer_value - feature uuid not found for altitude");
    }
#endif
  }
  if (isfinite(reading.iaq)) {
    feature_values_set("iaq", CHN_IAQ, reading.iaq);
#if ONLINE_FEATURES_ENABLED
    char feature_uuid[37];
    if (ha::get_feature_uuid_by_channel(saved_features, "iaq", CHN_IAQ, feature_uuid, sizeof(feature_uuid))) {
      ha::mqtt_notify_value(saved_device_uuid, feature_uuid, "iaq", reading.iaq, mqtt_config);
    } else {
      Serial.println("read_and_send_barometer_value - feature uuid not found for iaq");
    }
#endif
  }
  if (isfinite(reading.voc)) {
    feature_values_set("voc", CHN_VOC, reading.voc);
#if ONLINE_FEATURES_ENABLED
    char feature_uuid[37];
    if (ha::get_feature_uuid_by_channel(saved_features, "voc", CHN_VOC, feature_uuid, sizeof(feature_uuid))) {
      ha::mqtt_notify_value(saved_device_uuid, feature_uuid, "voc", reading.voc, mqtt_config);
    } else {
      Serial.println("read_and_send_barometer_value - feature uuid not found for voc");
    }
#endif
  }
  if (isfinite(reading.eco2)) {
    feature_values_set("eco2", CHN_ECO2, reading.eco2);
#if ONLINE_FEATURES_ENABLED
    char feature_uuid[37];
    if (ha::get_feature_uuid_by_channel(saved_features, "eco2", CHN_ECO2, feature_uuid, sizeof(feature_uuid))) {
      ha::mqtt_notify_value(saved_device_uuid, feature_uuid, "eco2", reading.eco2, mqtt_config);
    } else {
      Serial.println("read_and_send_barometer_value - feature uuid not found for eco2");
    }
#endif
  }
  float airpressure = reading.airpressure;
  if (!isnan(airpressure)) {
    Serial.printf("read_and_send_barometer_value - airpressure: %.2f hPa\n", airpressure);
    const char* feature_name = "airpressure";
    feature_values_set(feature_name, CHN_AIRPRESSURE, airpressure);
#if ONLINE_FEATURES_ENABLED
    char airpressure_feature_uuid[37];
    if (ha::get_feature_uuid_by_channel(saved_features, feature_name, CHN_AIRPRESSURE, airpressure_feature_uuid, sizeof(airpressure_feature_uuid))) {
      ha::mqtt_notify_value(saved_device_uuid, airpressure_feature_uuid, feature_name, airpressure, mqtt_config);
    } else {
      Serial.println("read_and_send_barometer_value - feature uuid not found for airpressure");
    }
#endif
  }
}

void read_and_send_co2_value() {
  const float value = co2_read();
  if (!isfinite(value)) {
    return;
  }
  feature_values_set("co2", CHN_CO2, value);
#if ONLINE_FEATURES_ENABLED
  char feature_uuid[37];
  if (ha::get_feature_uuid_by_channel(saved_features, "co2", CHN_CO2, feature_uuid, sizeof(feature_uuid))) {
    ha::mqtt_notify_value(saved_device_uuid, feature_uuid, "co2", value, mqtt_config);
  } else {
    Serial.println("read_and_send_co2_value - feature uuid not found for co2");
  }
#endif
}

void send_online_status() {
  Serial.println("send_online_status - called");
  const char* feature_name = "online";
  feature_values_set(feature_name, 1);
  char feature_uuid[37];
  if (ha::get_feature_uuid_by_channel(saved_features, feature_name, ha::CHN_ONLINE, feature_uuid, sizeof(feature_uuid))) {
    ha::mqtt_notify_value(saved_device_uuid, feature_uuid, feature_name, 1, mqtt_config);
  } else {
    Serial.println("send_online_status - feature uuid not found for online");
  }
}

void publish_initial_values() {
  Serial.println("publish_initial_values - called");
  read_and_send_barometer_value();
  read_and_send_co2_value();
#if ONLINE_FEATURES_ENABLED
  send_online_status();
#endif
}

void alarms_init() {
  alarm_barometer = Alarm.timerRepeat(30, read_and_send_barometer_value);
  Alarm.disable(alarm_barometer);
  alarm_co2 = Alarm.timerRepeat(5, read_and_send_co2_value);
  Alarm.disable(alarm_co2);
#if ONLINE_FEATURES_ENABLED
  alarm_online = Alarm.timerRepeat(60, send_online_status);
  Alarm.disable(alarm_online);
#endif
}

void alarms_enable() {
  Alarm.enable(alarm_barometer);
  Alarm.enable(alarm_co2);
#if ONLINE_FEATURES_ENABLED
  Alarm.enable(alarm_online);
#endif
}

void alarms_disable() {
  Alarm.disable(alarm_barometer);
  Alarm.disable(alarm_co2);
#if ONLINE_FEATURES_ENABLED
  Alarm.disable(alarm_online);
#endif
}

void init_sensors() {
  barometer_init_sensor();
  co2_init_sensor();
}

void mqtt_callback(char* topic, uint8_t* payload, unsigned int length) {
  Serial.println("mqtt_callback - called");
  // not used for this sensor device
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("setup - starting...");
  ha::display_init(display_config, display_policy);

  // 0. configure hardware
  rgbLedWrite(BOARD_RGB_LED_PIN, 0, 0, 0); 
  digitalWrite(BOARD_GREEN_LED_PIN, HIGH);
  pinMode(BOARD_GREEN_LED_PIN, OUTPUT);
  digitalWrite(BOARD_YELLOW_LED_PIN, HIGH);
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
  ha::schedule_network_report(saved_device_uuid, registration_config);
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
  // BSEC owns the BME688 and must run frequently, independently of publishing.
  barometer_update();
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
    ha::schedule_network_report(saved_device_uuid, registration_config);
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
  // triggers disconnect(), but that only fires at the next alarm tick (30-45 s).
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
