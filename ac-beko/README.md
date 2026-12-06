# ac-beko — COOLIX infrared controller

Receives signed MQTT controller commands and transmits COOLIX IR frames to a
compatible Beko air conditioner. It has no temperature or environmental sensor.

## Local operation

`ONLINE_FEATURES_ENABLED` defaults to `true` in `config.h`. Set it to `false`
and rebuild to skip WiFi, registration, MQTT, online heartbeats, and reading
stored device UUID/features. Local display values use `buildFeatures()` instead
of registration data.

IR hardware initialization and the display remain active. MQTT commands are
unavailable in local mode; this setting does not add local AC controls or send
IR commands automatically.

`secrets.h` and the external build dependencies are still required. Placeholder
credentials from `secrets-template` are sufficient for local mode.


## Hardware and connections

Use an **ESP32-S3**, the only supported board family. Connect a IR transmitter board, or an IR LED with a current-limited
transistor/MOSFET driver.

| Connection | Destination |
|---|---|
| IR driver control | GPIO4, `IR_SEND_PIN` |

### Configuration

This project includes its own `config.h`; edit it directly. No config template is required.

Edit `ac-beko/config.h` to match your wiring. Set `OLED_DISPLAY=false` if no
display is fitted.

## Supported features

Values match `buildFeatures()`. Setpoint uses 1 °C increments; power is boolean,
and mode/fan selections use the listed protocol codes.

| Feature | Range / allowed values | Step |
|---|---|---|
| `on` | 0 Off; 1 On | N/A (boolean) |
| `setpoint` | 17–30 °C | 1 °C |
| `mode` | 0 Cool; 1 Dry; 2 Auto; 3 Heat; 4 Fan | N/A (list) |
| `fanSpeed` | 0 Auto0; 1 Max; 2 Med; 4 Min; 5 Auto | N/A (list) |

Protocol reference: [IRremoteESP8266 2.9.0, `ir_Coolix.h`](https://github.com/crankyoldgit/IRremoteESP8266/blob/v2.9.0/src/ir_Coolix.h).

## Limitations

Commands are accepted after setup and MQTT connection. There is no appliance
feedback: displayed settings reflect requested values, which may differ from
the AC after a missed IR frame, manual remote use, or power loss. Verify every
mode and fan setting on your unit; the Beko brand alone does not establish
COOLIX compatibility.

## Libraries and build

Run these commands from the repository root with Arduino CLI installed:

```sh
arduino-cli lib install "ArduinoJson"@7.4.3 "PubSubClient"@2.8.0 \
  "TimeAlarms"@1.5.0 "Time"@1.6.1
arduino-cli lib install "IRremoteESP8266"@2.9.0
```

The shared [HomeAnthillDisplay](../libraries/HomeAnthillDisplay/README.md) library
requires these build dependencies even with `OLED_DISPLAY=false`. OLED hardware
remains optional:


```sh
arduino-cli lib install "Adafruit GFX Library"@1.12.6 \
  "Adafruit SSD1306"@2.5.17 "Adafruit BusIO"@1.17.4
```

Prepare credentials if missing:

```sh
cp secrets-template ac-beko/secrets.h
# Edit ac-beko/secrets.h: WiFi, admission and MQTT settings.
# Set MANUFACTURER and MODEL in ac-beko/config.h.
arduino-cli compile --libraries ./libraries --fqbn esp32:esp32:esp32s3 ./ac-beko/ac-beko.ino
```

If changing TLS, keep `SSL`, `SERVER_PORT`, and `MQTT_PORT` consistent.
Replace `<PORT>` with the board's serial port; serial output uses 115200 baud:

```sh
arduino-cli upload --fqbn esp32:esp32:esp32s3 --port "<PORT>" ./ac-beko/ac-beko.ino
```
## Tests

Requires CMake, a native C++ compiler, and network access on first configuration
to fetch GoogleTest and ArduinoJson. No ESP32 board is required.

```sh
cmake -S ac-beko/tests -B ac-beko/tests/build
cmake --build ac-beko/tests/build --parallel
ctest --test-dir ac-beko/tests/build --output-on-failure
```
