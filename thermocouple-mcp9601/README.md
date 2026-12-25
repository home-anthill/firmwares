# thermocouple-mcp9601 — thermocouple temperature sensor

Reads a configurable thermocouple (type K by default) through `Adafruit_MCP9601` every 5 seconds and
publishes temperature over MQTT, with an online heartbeat every 60 seconds.
Uses the standard sensor connection flow; sampling pauses during network outages.

## Local operation

`ONLINE_FEATURES_ENABLED` defaults to `true` in `config.h`. Set it to `false`
and rebuild to skip WiFi, registration, MQTT, online heartbeats, and reading
stored device UUID/features. Local display values use `buildFeatures()` instead
of registration data.

`secrets.h` and the external build dependencies are still required. Placeholder
credentials from `secrets-template` are sufficient for local mode.


## Hardware and connections

Use an ESP32, an MCP9601 thermocouple PCB at `0x67`, and a matching thermocouple probe (type K by default).
The MCP9601 must report device ID `0x41`; MCP9600 is not supported.

| Connection | ESP32-S3 |
|---|---|
| MCP9601 SDA / SCL | GPIO39 / GPIO40 |
| Thermocouple + / - | Board TC+ / TC- terminals |
| Optional SSD1306 SDA / SCL | Same I2C bus |

This project includes its own `config.h`; edit it directly. No config template is required.

Edit `thermocouple-mcp9601/config.h` for your wiring and I2C address. OLED and
its button are disabled by default. Configure the converter address and probe type before building:

```cpp
#define THERMOCOUPLE_I2C_ADDRESS 0x67
#define THERMOCOUPLE_TYPE 'K' // K, J, T, N, S, E, B or R
```

Changing the address or probe type requires rebuilding and reflashing.
The selected type configures the converter and sets the firmware validation and
registration limits via `THERMOCOUPLE_MIN_C` and `THERMOCOUPLE_MAX_C` in
`config.h`. Unsupported selections fail compilation. Use 3.3 V I2C pull-ups.
MCP9601 probe diagnostics require the PCB's
VSENSE bias network.

## Supported features

| Feature | Range / allowed values | Step |
|---|---|---|
| `temperature` | Limits from the selected type in `config.h` (K default: -200 to 1372 °C) | 0.0625 °C |


Range and step follow the [Microchip MCP960X datasheet](https://www.microchip.com/content/dam/mchp/documents/OTH/ProductDocuments/DataSheets/MCP960X-Data-Sheet-20005426.pdf).
The step is digital resolution, not accuracy; the probe and its insulation may
have a narrower usable range. Firmware uses 18-bit conversion with filtering off.
The firmware verifies registers `0x05` and `0x06` after configuration and
sets the register pointer with a STOP before each runtime read. It waits 500 ms
at startup and checks TH Update before accepting a temperature reading.
Reliable measurements require the probe and cold-junction terminals to settle;
that time depends on the probe, mounting and temperature change. There is no
universal warm-up time. Keep terminals away from ESP32/regulator heat.

MCP9601 open/short-circuit status, nonfinite values and values outside the existing firmware range
skip temperature publication; the next valid reading resumes it. Online status
indicates connectivity, not sensor health. A short between probe wires can act
as a new junction and may remain undetected. Runtime reads check the I2C byte
count and log the raw register values over Serial. Failed initialization requires a restart.

## Arduino libraries

The shared [HomeAnthillDisplay](../libraries/HomeAnthillDisplay/README.md) library
requires the listed OLED libraries to build even with `OLED_DISPLAY=false`.
OLED hardware remains optional.

```bash
arduino-cli lib install "ArduinoJson"@7.4.3 "PubSubClient"@2.8.0 \
  "TimeAlarms"@1.5.0 "Time"@1.6.1 "Adafruit MCP9600 Library"@2.0.4 \
  "Adafruit BusIO"@1.17.4 "Adafruit GFX Library"@1.12.6 "Adafruit SSD1306"@2.5.17
```

The MCP9600 library also contains the `Adafruit_MCP9601` class.

## Temperature status and MQTT error alarms

Sensor faults publish a signed alarm on
`alarms/<deviceUuid>/features/<statusFeatureUuid>/temperature-status`, using
the same envelope and HMAC canonical format as thermostat alarms. The signed
feature name is `temperatureStatus`; `payload.value` contains the error code:

| Code | Meaning |
|---|---|
| 0 | Recovery / OK status |
| 1 | MCP9601 initialization failed (missing device or incorrect identity) |
| 2 | MCP9601 open circuit or input out of range |
| 3 | MCP9601 short-circuit probe status |
| 4 | MCP9601 open/range and short-circuit status bits both set |
| 5 | Nonfinite temperature, or value outside the existing firmware range |
| 6 | I2C read failed for the STATUS register (0x04) |
| 7 | I2C read failed for the hot-junction temperature register (0x00) |

`temperatureStatus` is a separate registered sensor feature with its own UUID.
The firmware samples every five seconds. A fault is confirmed on the first
faulty sample at least `TEMPERATURE_FAULT_CONFIRM_MS` after the first nonzero status,
provided no healthy sample or pause in sampling has interrupted the run. Changes between
nonzero codes count toward the same interval. Invalid temperatures are skipped
during confirmation, and a healthy sample clears the fault immediately.

The firmware publishes changes in the confirmed status code to
`sensors/<deviceUuid>/temperature-status` for normal MongoDB persistence and API
retrieval. Status starts at 0 and a return to 0 is published after a fault.
With a nonzero status, the OLED shows the error code (for example,
`Error 2`) and a short description such as `Open circ.`. The firmware skips updating the cached
temperature and publishing it to MQTT until a valid reading restores the
temperature display.

Nonzero fault transitions and nonzero status on MQTT reconnection additionally
publish the signed alarm above with a separate nonce. Repeated identical faults
do not repeat alarms between reconnects. The first valid reading after a
confirmed fault publishes status telemetry and a signed `temperature-status`
alarm, both with value 0. The alarm receiver and notifier use this event to send
“Temperature sensor recovered.” The GUI and app hide a status
card whose value is 0. Online heartbeats remain independent of probe health.
Initialization failure requires reboot before initialization is attempted again.

Existing devices need registration of the new `temperatureStatus` feature before
using this firmware; its UUID is distinct from the `temperature` feature UUID.
No parallel Redis current-status store or custom status API is required. Only `temperatureStatus` is supported by this change.

The I2C codes identify the failed register read. They do not distinguish a timeout
from a NACK when Wire returns an incomplete response.

## Build and run

From the repository root, with Arduino CLI and ESP32 board support installed:

```bash
cp secrets-template thermocouple-mcp9601/secrets.h
# Edit secrets.h for WiFi, admission and MQTT settings.
# Set MANUFACTURER and MODEL in config.h.
arduino-cli compile --libraries ./libraries --fqbn esp32:esp32:esp32s3 thermocouple-mcp9601
arduino-cli upload --fqbn esp32:esp32:esp32s3 --port /dev/ttyUSB0 thermocouple-mcp9601
```

Use the matching board identifier and serial port. Monitor Serial at 115200 baud.

## Tests

```bash
cmake -S thermocouple-mcp9601/tests -B thermocouple-mcp9601/tests/build
cmake --build thermocouple-mcp9601/tests/build
ctest --test-dir thermocouple-mcp9601/tests/build --output-on-failure
```

Host tests cover all supported probe type selections, MCP9601 identity, rejection
of MCP9600, probe faults, invalid readings, registration,
publishing and shared modules. Verify real probe disconnection/reconnection and
temperature accuracy on hardware.

MQTT topic names use lowercase kebab-case (`temperature-status`). Registered feature names and HMAC signing retain `temperatureStatus`. Deploy the firmware, producer, and alarm-receiver changes together.
