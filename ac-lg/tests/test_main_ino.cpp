#include <HomeAnthillDisplay.h>
#include <gtest/gtest.h>
#include <cstring>
#include <functional>
#include <vector>
#include <string>

// Mock headers — must come before any production include.
#include <Arduino.h>
#include "WiFi.h"
#include "WiFiClientSecure.h"
#include "PubSubClient.h"

#include <ArduinoJson.h>

// secrets.h must come before any firmware header that uses SSL/MANUFACTURER/MODEL.
#include "config.h"
#include "secrets.h"
#include "device_features.h"

// Headers from the firmware (needed for function signatures only).
#include <HomeAnthillCore.h>
#include "ir_lg_controller.h"


// =============================================================================
// Stubs — provide every external symbol that <main-project-arduino-file>.ino references.
//
// None of the dependent .cpp files are compiled into this target.  These stubs
// link cleanly AND let tests control the observable behaviour of each boundary.
// setup() and loop() compile and link but are never called from tests: they
// orchestrate full I/O sequences that are not meaningfully unit-testable.
// =============================================================================

// --- MQTT global supplied by the library (stubbed here) ---------------

PubSubClient     mqtt_client;

const char* const ha::ca_cert = "test-ca";

// --- WiFi -----------------------------------------------------------


void ha::wifi_reconnect(const ha::WifiConfig& /*config*/, char* /*mac*/) {}
int  ha::wifi_get_status()          { return WL_CONNECTED; }

void ha::wifi_connect(const ha::WifiConfig& /*config*/, char* mac) {
  strncpy(mac, "aa:bb:cc:dd:ee:ff", 17);
  mac[17] = '\0';
}

// --- registration -----------------------------------------------------------

int ha::register_server(WiFiClient&, const char*, const JsonDocument&,
                            const ha::RegistrationConfig&, bool) {
  return 0;
}


// --- Shared MQTT -----------------------------------------------------------

void ha::mqtt_init(Client& /*c*/, std::function<void(char*, uint8_t*, unsigned int)> /*cb*/, const ha::MqttConfig& /*config*/) {}
void ha::mqtt_connect(const char* /*uuid*/, const ha::MqttConfig& /*config*/) {}
void ha::mqtt_notify_value(const char* /*device_uuid*/, const char* /*feature_uuid*/, const char* /*type*/, float /*value*/,
                                const ha::MqttConfig& /*config*/, bool /*integer_value*/, const char* /*topic_name*/) {}

// --- display ----------------------------------------------------------------

static int g_update_display_calls = 0;
static int g_display_message_calls = 0;
static std::string g_last_display_message_title;
static std::string g_last_display_message_detail;

void ha::display_init(const ha::DisplayConfig&, const ha::DisplayPolicy&) {}
void ha::display_update() {
  g_update_display_calls++;
}
void ha::display_force_update() {
  g_update_display_calls++;
}
void ha::display_show_message(const char* title, const char* detail) {
  g_display_message_calls++;
  g_last_display_message_title = title == nullptr ? "" : title;
  g_last_display_message_detail = detail == nullptr ? "" : detail;
}
void ha::display_set_connectivity_status(bool, bool) {}
void ha::display_sleep_for(unsigned long) {}

// --- feature_values ---------------------------------------------------------

struct FeatureValueSetCall {
  std::string name;
  float value;
};

struct FeatureValueCapture {
  std::vector<FeatureValueSetCall> set_calls;
  int init_calls{0};

  static FeatureValueCapture& instance() {
    static FeatureValueCapture s;
    return s;
  }
  static void reset() { instance() = FeatureValueCapture{}; }
};

void ha::feature_values_init(JsonArray /*features*/, bool /*controller_defaults*/) {
  FeatureValueCapture::instance().init_calls++;
}
void feature_values_clear() {}
size_t feature_values_count() { return FeatureValueCapture::instance().set_calls.size(); }
bool feature_values_get(size_t index, FeatureValue* value) {
  if (value == nullptr || index >= FeatureValueCapture::instance().set_calls.size()) {
    return false;
  }

  const FeatureValueSetCall& call = FeatureValueCapture::instance().set_calls[index];
  memset(value, 0, sizeof(*value));
  strncpy(value->name, call.name.c_str(), sizeof(value->name) - 1);
  strncpy(value->unit, "-", sizeof(value->unit) - 1);
  value->value = call.value;
  value->has_value = true;
  return true;
}
bool feature_values_set(const char* name, float value) {
  FeatureValueCapture::instance().set_calls.push_back({
    name ? name : "",
    value
  });
  return true;
}

bool feature_values_set_by_uuid(const char* name, const char* uuid, float value) {
  return uuid != nullptr && feature_values_set(name, value);
}

// --- ir_lg — capture ir_send_command calls ----------------------------------

struct IrSendCommandCall {
  std::string topic;
  std::string payload;
  unsigned int length;
};

struct IrCommandCapture {
  std::vector<IrSendCommandCall> calls;

  static IrCommandCapture& instance() {
    static IrCommandCapture s;
    return s;
  }
  static void reset() { instance().calls.clear(); }
};

void ir_init() {}

void ir_send_command(const char* /*uuid*/, const char* /*mac*/,
                     JsonArray /*features*/, char* topic, uint8_t* payload,
                     unsigned int length) {
  IrCommandCapture::instance().calls.push_back({
    topic   ? topic   : "",
    payload ? std::string(reinterpret_cast<char*>(payload), length) : "",
    length
  });
}

// --- storage ----------------------------------------------------------------

void   storage_get_features(JsonArray /*arr*/) {}
size_t storage_set_features(JsonArray /*arr*/) { return 0; }

static char   g_stored_uuid[37] = {};
static size_t g_stored_uuid_len  = 0;

size_t storage_get_uuid(char* buf) {
  if (buf) {
    strncpy(buf, g_stored_uuid, 36);
    buf[36] = '\0';
  }
  return g_stored_uuid_len;
}
size_t storage_set_uuid(const char* uuid) {
  strncpy(g_stored_uuid, uuid, 36);
  g_stored_uuid[36] = '\0';
  g_stored_uuid_len = strlen(g_stored_uuid);
  return g_stored_uuid_len;
}

// =============================================================================
// Forward-declare the private functions defined in <main-project-arduino-file>.ino.
// =============================================================================


// Expose .ino globals so the fixture can reset them between tests.
extern JsonDocument doc_features;
extern JsonArray    saved_features;
extern char         saved_device_uuid[37];

// =============================================================================
// Fixture
// =============================================================================

class MainInoTest : public ::testing::Test {
protected:
  void SetUp() override {
    doc_features.clear();
    saved_features = doc_features.to<JsonArray>();
    memset(saved_device_uuid, 0, sizeof(saved_device_uuid));

    IrCommandCapture::reset();
    FeatureValueCapture::reset();
    g_update_display_calls = 0;
    g_stored_uuid_len = 0;
    memset(g_stored_uuid, 0, sizeof(g_stored_uuid));
    g_display_message_calls = 0;
    g_last_display_message_title.clear();
    g_last_display_message_detail.clear();
    mock_set_millis(0);
  }

  void addFeature(const char* name, const char* uuid) {
    JsonObject f = saved_features.add<JsonObject>();
    f["name"] = name;
    if (strcmp(name, "online") == 0) {
      f["channel"] = ha::CHN_ONLINE;
    }
    f["uuid"] = uuid;
  }
};

// =============================================================================
// buildFeatures
// =============================================================================

TEST_F(MainInoTest, BuildFeaturesReturnsSixFeatures) {
  JsonDocument result = buildFeatures();
  JsonArray    arr    = result.as<JsonArray>();

  ASSERT_EQ(arr.size(), 6u);
  EXPECT_STREQ(arr[0]["name"].as<const char*>(), "on");
  EXPECT_STREQ(arr[1]["name"].as<const char*>(), "setpoint");
  EXPECT_STREQ(arr[2]["name"].as<const char*>(), "mode");
  EXPECT_STREQ(arr[3]["name"].as<const char*>(), "fanSpeed");
  EXPECT_STREQ(arr[4]["name"].as<const char*>(), "online");
  EXPECT_STREQ(arr[5]["name"].as<const char*>(), "reboot");
}

TEST_F(MainInoTest, BuildFeaturesHasCorrectFieldsPerEntry) {
  JsonDocument result = buildFeatures();
  JsonArray    arr    = result.as<JsonArray>();

  // Command features are type "controller"; online is a sensor heartbeat.
  for (size_t i = 0; i < 4; i++) {
    EXPECT_STREQ(arr[i]["type"].as<const char*>(), "controller") << "entry " << i;
    EXPECT_TRUE(arr[i]["enable"].as<bool>()) << "entry " << i;
  }
  EXPECT_STREQ(arr[4]["type"].as<const char*>(), "sensor");
  EXPECT_TRUE(arr[4]["enable"].as<bool>());
  EXPECT_STREQ(arr[5]["type"].as<const char*>(), "controller");
  EXPECT_STREQ(arr[5]["channel"].as<const char*>(), CHN_REBOOT);
  EXPECT_FALSE(arr[5]["enable"].as<bool>());
  EXPECT_STREQ(arr[5]["spec"]["format"].as<const char*>(), "bool");

  // Per-feature specifics
  EXPECT_STREQ(arr[0]["unit"].as<const char*>(), "-");
  EXPECT_EQ(arr[0]["order"].as<int>(), 1);

  EXPECT_STREQ(arr[1]["unit"].as<const char*>(), "°C");
  EXPECT_EQ(arr[1]["order"].as<int>(), 2);

  EXPECT_STREQ(arr[2]["unit"].as<const char*>(), "-");
  EXPECT_EQ(arr[2]["order"].as<int>(), 3);

  EXPECT_STREQ(arr[3]["unit"].as<const char*>(), "-");
  EXPECT_EQ(arr[3]["order"].as<int>(), 4);

  EXPECT_STREQ(arr[4]["unit"].as<const char*>(), "-");
  EXPECT_EQ(arr[4]["order"].as<int>(), 5);
}

TEST_F(MainInoTest, BuildFeaturesIncludesAdmissionSpecs) {
  JsonDocument result = buildFeatures();
  JsonArray    arr    = result.as<JsonArray>();

  JsonObject onSpec = arr[0]["spec"].as<JsonObject>();
  ASSERT_FALSE(onSpec.isNull());
  EXPECT_STREQ(onSpec["format"].as<const char*>(), "bool");
  EXPECT_TRUE(onSpec["min"].isNull());
  EXPECT_TRUE(onSpec["max"].isNull());
  EXPECT_TRUE(onSpec["step"].isNull());
  EXPECT_TRUE(onSpec["list"].isNull());

  JsonObject setpointSpec = arr[1]["spec"].as<JsonObject>();
  ASSERT_FALSE(setpointSpec.isNull());
  EXPECT_STREQ(setpointSpec["format"].as<const char*>(), "int");
  EXPECT_FLOAT_EQ(setpointSpec["min"].as<float>(), 16.0f);
  EXPECT_FLOAT_EQ(setpointSpec["max"].as<float>(), 30.0f);
  EXPECT_FLOAT_EQ(setpointSpec["step"].as<float>(), 1.0f);
  EXPECT_TRUE(setpointSpec["list"].isNull());

  JsonObject modeSpec = arr[2]["spec"].as<JsonObject>();
  ASSERT_FALSE(modeSpec.isNull());
  EXPECT_STREQ(modeSpec["format"].as<const char*>(), "list");
  EXPECT_TRUE(modeSpec["min"].isNull());
  EXPECT_TRUE(modeSpec["max"].isNull());
  EXPECT_TRUE(modeSpec["step"].isNull());
  JsonArray modeList = modeSpec["list"].as<JsonArray>();
  ASSERT_EQ(modeList.size(), 5u);
  EXPECT_EQ(modeList[0]["value"].as<int>(), 0);
  EXPECT_STREQ(modeList[0]["text"].as<const char*>(), "Cool");
  EXPECT_EQ(modeList[1]["value"].as<int>(), 1);
  EXPECT_STREQ(modeList[1]["text"].as<const char*>(), "Dry");
  EXPECT_EQ(modeList[2]["value"].as<int>(), 2);
  EXPECT_STREQ(modeList[2]["text"].as<const char*>(), "Fan");
  EXPECT_EQ(modeList[3]["value"].as<int>(), 3);
  EXPECT_STREQ(modeList[3]["text"].as<const char*>(), "Auto");
  EXPECT_EQ(modeList[4]["value"].as<int>(), 4);
  EXPECT_STREQ(modeList[4]["text"].as<const char*>(), "Heat");

  JsonObject fanSpeedSpec = arr[3]["spec"].as<JsonObject>();
  ASSERT_FALSE(fanSpeedSpec.isNull());
  EXPECT_STREQ(fanSpeedSpec["format"].as<const char*>(), "list");
  EXPECT_TRUE(fanSpeedSpec["min"].isNull());
  EXPECT_TRUE(fanSpeedSpec["max"].isNull());
  EXPECT_TRUE(fanSpeedSpec["step"].isNull());
  JsonArray fanSpeedList = fanSpeedSpec["list"].as<JsonArray>();
  ASSERT_EQ(fanSpeedList.size(), 4u);
  EXPECT_EQ(fanSpeedList[0]["value"].as<int>(), 10);
  EXPECT_STREQ(fanSpeedList[0]["text"].as<const char*>(), "Max");
  EXPECT_EQ(fanSpeedList[1]["value"].as<int>(), 2);
  EXPECT_STREQ(fanSpeedList[1]["text"].as<const char*>(), "Med");
  EXPECT_EQ(fanSpeedList[2]["value"].as<int>(), 0);
  EXPECT_STREQ(fanSpeedList[2]["text"].as<const char*>(), "Min");
  EXPECT_EQ(fanSpeedList[3]["value"].as<int>(), 5);
  EXPECT_STREQ(fanSpeedList[3]["text"].as<const char*>(), "Auto");

  JsonObject onlineSpec = arr[4]["spec"].as<JsonObject>();
  ASSERT_FALSE(onlineSpec.isNull());
  EXPECT_STREQ(onlineSpec["format"].as<const char*>(), "bool");
}

// =============================================================================
// MQTT command envelope
// =============================================================================

void mqtt_callback(char* topic, uint8_t* payload, unsigned int length);

TEST_F(MainInoTest, MqttCallbackIgnoresUntrackedControllerValues) {
  char topic[] = "devices/dev-uuid/values";
  char payload[] = R"([{"featureUuid":"on-uuid","featureName":"on","value":1}])";
  mqtt_callback(topic, reinterpret_cast<uint8_t*>(payload), strlen(payload));

  EXPECT_TRUE(IrCommandCapture::instance().calls.empty());
  EXPECT_TRUE(FeatureValueCapture::instance().set_calls.empty());
}


static int appliedCommands;
bool apply_tracked_ir_command(JsonArray, JsonArray, char* message, size_t capacity) {
  ++appliedCommands;
  snprintf(message, capacity, "IR frame sent: 0x1234");
  return true;
}

TEST_F(MainInoTest, MqttCallbackAcknowledgesTrackedCommandAndResendsResultOnDuplicate) {
  constexpr char device[] = "870a59f6-b8b5-4320-9db1-7ca160ddb14d";
  constexpr char feature[] = "c79947e1-a745-40f0-8807-4558ed1c0c17";
  constexpr char command[] = "c2d94c15-d12c-4734-a3ef-ab9f505b0e1c";
  strcpy(saved_device_uuid, device);
  doc_features = buildFeatures();
  saved_features = doc_features.as<JsonArray>();
  saved_features[0]["uuid"] = feature;
  extern char mac_address[18];

  JsonDocument batch;
  JsonObject value = batch.to<JsonArray>().add<JsonObject>();
  value["deviceUuid"] = device;
  value["mac"] = mac_address;
  value["model"] = "ac-lg";
  value["featureUuid"] = feature;
  value["featureName"] = "on";
  value["payload"]["value"] = 1;
  std::string encoded;
  serializeJson(batch, encoded);

  JsonDocument envelope;
  envelope["commandId"] = command;
  envelope["batch"] = encoded;
  envelope["expiresAt"] = static_cast<long>(time(nullptr)) + 15;
  envelope["signature"] = "aabbccddeeff00112233445566778899aabbccddeeff00112233445566778899";
  std::string body;
  serializeJson(envelope, body);
  std::string topic = std::string("devices/") + device + "/values";

  mqtt_callback(topic.data(), reinterpret_cast<uint8_t*>(body.data()), body.size());
  mqtt_callback(topic.data(), reinterpret_cast<uint8_t*>(body.data()), body.size());

  EXPECT_EQ(appliedCommands, 1);
  EXPECT_EQ(MqttMockState::instance().last_publish_topic, std::string("devices/") + device + "/acks/" + command);
  JsonDocument reply;
  ASSERT_FALSE(deserializeJson(reply, MqttMockState::instance().last_publish_payload));
  EXPECT_STREQ(reply["result"]["status"], "confirmed");
  EXPECT_STREQ(reply["result"]["message"], "IR frame sent: 0x1234");
  EXPECT_EQ(reply["result"]["appliedValues"][0]["value"].as<int>(), 1);
}

// The sketch host tests stub the ESP32 network-report worker.
void ha::schedule_network_report(const char*, const ha::RegistrationConfig&) {}
