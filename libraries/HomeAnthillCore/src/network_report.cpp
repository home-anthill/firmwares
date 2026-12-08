#include "anthill/network_report.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>

#include "anthill/wifi.h"

namespace ha {
namespace {

constexpr uint32_t REPORT_INTERVAL_MS = 6 * 60 * 60 * 1000;
constexpr uint32_t FIRST_RETRY_MS = 30000;
constexpr uint32_t MAX_RETRY_MS = 5 * 60 * 1000;
constexpr uint16_t HTTP_TIMEOUT_MS = 5000;

struct NetworkReport {
  char device_uuid[37];
  RegistrationConfig config;
};

bool send_report(WiFiClient& client, const NetworkReport& report, const IPAddress& lan_ip) {
  const auto& config = report.config;
  String url = config.tls ? "https://" : "http://";
  url += config.domain;
  url += ':';
  url += config.port;
  url += "/admission/devices/";
  url += report.device_uuid;
  url += "/network";

  HTTPClient http;
  http.setConnectTimeout(HTTP_TIMEOUT_MS);
  http.setTimeout(HTTP_TIMEOUT_MS);
  if (!http.begin(client, url)) {
    Serial.println("network_report - cannot initialize HTTP request");
    return false;
  }
  http.addHeader("Content-Type", "application/json");
  const String lan_ip_text = lan_ip.toString();
  JsonDocument body;
  body["apiToken"] = config.api_token;
  body["lanIp"] = lan_ip_text;
  String payload;
  if (body.overflowed() || serializeJson(body, payload) != measureJson(body)) {
    http.end();
    return false;
  }
  const int status = http.PATCH(payload);
  http.end();
  if (status == HTTP_CODE_NO_CONTENT) {
    Serial.printf("network_report - Admission accepted the device network report (LAN IP: %s)\n",
                  lan_ip_text.c_str());
    return true;
  }
  Serial.printf("network_report - failed to send the device network report (HTTPClient result: %d)\n", status);
  return false;
}

bool report_network(const NetworkReport& report, const IPAddress& lan_ip) {
  if (report.config.tls) {
    WiFiClientSecure client;
    client.setCACert(ca_cert);
    client.setHandshakeTimeout(5);
    return send_report(client, report, lan_ip);
  }
  WiFiClient client;
  return send_report(client, report, lan_ip);
}

void network_report_task(void* argument) {
  const auto& report = *static_cast<const NetworkReport*>(argument);
  uint32_t retry_ms = FIRST_RETRY_MS;
  for (;;) {
    const IPAddress lan_ip = WiFi.localIP();
    uint32_t wait_ms = FIRST_RETRY_MS;
    if (WiFi.status() == WL_CONNECTED && lan_ip != IPAddress(0, 0, 0, 0)) {
      if (report_network(report, lan_ip)) {
        wait_ms = REPORT_INTERVAL_MS;
        retry_ms = FIRST_RETRY_MS;
      } else {
        wait_ms = retry_ms;
        retry_ms = std::min(retry_ms * 2, MAX_RETRY_MS);
      }
    }
    // A reconnect notification wakes the task early, even if it arrived
    // while the previous request was in progress.
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms)) > 0) {
      retry_ms = FIRST_RETRY_MS;
    }
  }
}

}  // namespace

void schedule_network_report(const char* device_uuid, const RegistrationConfig& config) {
  static TaskHandle_t task = nullptr;
  static NetworkReport report{};
  if (task != nullptr) {
    xTaskNotifyGive(task);
    return;
  }

  if (strlen(device_uuid) != sizeof(report.device_uuid) - 1) {
    return;
  }
  memcpy(report.device_uuid, device_uuid, sizeof(report.device_uuid));
  report.config = config;
  if (xTaskCreate(network_report_task, "network_report", 8192, &report,
                  tskIDLE_PRIORITY + 1, &task) != pdPASS) {
    Serial.println("network_report - cannot start task");
  }
}

}  // namespace ha
