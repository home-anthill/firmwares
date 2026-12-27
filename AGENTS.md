# AGENTS.md

## Working in this repo

- Use two-space indentation, snake_case function names, UTF-8, and a trailing newline. Use ASCII hyphen-minus for minus signs. Put conditional bodies on separate lines and log sensor errors where they are handled.
- Assume the current design and data format. Add compatibility, fallbacks, or migration paths only when requested. Use ArduinoJson v7 `JsonDocument`.
- Read the device README and current `config.h` before changing pins, timing, drivers, or feature metadata. Keep all explicit GPIO assignments in the device's `config.h`.
- Use the existing `config.h` and gitignored `secrets.h`. Copy `secrets-template` only when credentials are missing. Never overwrite or print real secrets. If changing `SSL`, update both HTTP and MQTT ports. Profile token rotation requires updating `secrets.h` and reflashing affected devices.

## Build and test

- Arduino firmware targets ESP32-S3. Use `./build-all.sh` for builds and host tests, or use `--build-only` or `--test-only` separately. The active firmware list is in that script and `.github/workflows/run-build.yml`.
- From a sketch directory, build with `arduino-cli compile --libraries ../libraries --fqbn esp32:esp32:esp32s3 ./<sketch>.ino`. Use the device README for dependencies and upload instructions.
- From the repo root, test a single sketch with `cmake -S <sketch>/tests -B <sketch>/tests/build`, `cmake --build <sketch>/tests/build`, and `ctest --test-dir <sketch>/tests/build --output-on-failure`. Host suites use GoogleTest and Arduino/ESP32 mocks. Validate sensor accuracy or IR behavior on hardware when applicable.
- `thermostat-mcp9600-simulator` and `thermocouple-mcp9601-simulator` are separate ESP-IDF projects. Follow their READMEs for wiring and bench checks. Keep their READMEs and CI aligned on ESP-IDF v6.1.1 and ESP32-S3.
- For a new Arduino firmware, add its sketch, device features, `config.h`, README, and host tests, then update both the build script and CI matrix.

## Shared firmware contracts

- Include `<HomeAnthillCore.h>` directly. Include `<HomeAnthillConfig.h>` after local `config.h` and `secrets.h`. Keep libraries independent of sketch settings. The sketch owns its plain or TLS client and sets `ha::ca_cert` on TLS clients. Use shared networking and storage APIs directly.
- Use `HomeAnthillDisplay` and `<HomeAnthillDisplayConfig.h>` for SSD1306. Put only custom presentation policy in the sketch. Keep display state and driver ownership in the library. `OLED_DISPLAY=false` skips hardware operations, and host display tests enable it with `HOME_ANTHILL_TEST_OLED_DISPLAY`.
- Keep device-specific `CHN_` constants in the local `device_features.h` and use shared `ha::CHN_ONLINE`. Register at most one `online` feature, with channel `online`. Channels must be unique within a device. Resolve feature UUIDs by canonical name and channel.
- `buildFeatures()` defines registration metadata. Optional `displayName` accepts 2-20 ASCII letters or digits and defaults to `name` in admission. Keep the canonical `name` in MQTT feature logic and signing.
- Registration POSTs JSON with `mac`, `manufacturer`, `model`, `apiToken`, and `features`. On HTTP 200, validate identity and save the device UUID and feature records. On HTTP 409 with `{"message":"Already registered"}`, reuse the saved identity from Preferences. Other conflicts and missing saved identity fail registration.
- Sign outbound telemetry with HMAC-SHA256 using `API_TOKEN` over `deviceUuid\nfeatureUuid\nfeatureName\ntimestamp\nnonce\npayloadJson`. Keep this aligned with `consumer` and `alarm-receiver`. Require a valid clock and keep the token out of the MQTT envelope.
- Use lowercase kebab-case MQTT sensor topic suffixes. Map aliases such as `temperature-status` to the canonical `temperatureStatus` for signing and downstream feature identity. Heartbeat topic is `online/<device_uuid>/features/<feature_uuid>`.
- Controllers subscribe to `devices/<uuid>/values`. Verify signatures, time skew, device UUID, MAC, model, and feature identity before claiming the nonce in the 32-entry replay cache and applying a command.
- Call `Alarm.delay(100)` in Arduino loops. Disconnect when `mqtt_client.loop()` fails. Shared MQTT publish failures also disconnect to trigger reconnection. Keep the 15-second socket timeout.
- Ordinary sensors enable telemetry alarms only when MQTT is connected. Keep local sampling and control behavior for the thermostat and pH local mode.

## Device constraints

- **thermostat**: Read the [README](thermostat/README.md) before touching control logic, GPIO, or safety behavior. Keep `outputs_init()` as the first hardware action in `setup()` and preload inactive latches before enabling output drivers. HEAT, COLD, FAN, and PUMP each require external bias at their configured inactive level through reset, flashing, and power loss. Review the hardware bias if polarity changes.
- **thermostat**: Keep local control offline-first, with alarms running before Wi-Fi and connectivity retries managed by the sketch state machine. Configuration commands contain both setpoint and tolerance and replace the persisted state. `OPERATING_MODE` is 0 for cooling and 1 for heating. Runtime mode is -1 cooling fault, 0 sleep, 1 cold, and 2 heat. Preserve hysteresis across sleep, enabled rise checks, latched faults, and FAN cooldown. Host tests must cover heating, cooling, and cooling with either or both rise checks disabled.
- **thermostat**: Keep the MCP9600 driver. The accepted-reading timeout uses fresh, finite readings, including unchanged readings. Cached samples do not renew it. A timeout latches a sensor fault and shuts down active outputs with normal FAN cooldown. The driver cannot establish I2C success or detect a sensor that keeps returning a frozen value.
- **ph**: Preserve two-point calibration, the `ph-meter` / `cal` version-1 record, slope and stability checks, explicit save confirmation, and stale or saturated sample rejection. Keep calibration UI on the shared display overlay. `ONLINE_FEATURES_ENABLED=false` preserves local sampling and calibration without networking.
- **pm**: Use only the SEN65 driver. Read all eight fields together, drop the sample on read error, and skip individual nonfinite fields. Use the documented output ranges for registration.
- **airquality-airpressure**: BSEC2 owns the BME688 and its heater. Keep the continuous update and stale-sample checks. Skip gas outputs at accuracy zero. Distinguish SCD43 CO2 from BSEC equivalent CO2.
- **ac-lg**: Use IRremoteESP8266 protocol constants in registration lists and command dispatch. Test IR changes on the appliance. Published settings reflect requests, since the appliance sends no acknowledgment.
- **motion**: Document effective UART pins from the actual ESP32 argument order. Current configuration emphasizes moving targets.
- **thermocouple-mcp9601**: Keep the MCP9601 temperature and `temperatureStatus` features separate from the MCP9600 thermostat. Nonzero status transitions and reconnects with nonzero status emit signed alarms. Recovery to zero is telemetry only.

## Device documentation

Keep wiring, dependencies, setup commands, feature tables, sensor limits, and timing in each device README. Match feature tables to `buildFeatures()` and omit the common heartbeat row. Verify pins against code and use manufacturer sources for limits. Distinguish registration resolution from accuracy, startup readiness from settling, and measured values from estimates or requested settings. Describe metadata discrepancies without changing the contract as part of a docs edit.
