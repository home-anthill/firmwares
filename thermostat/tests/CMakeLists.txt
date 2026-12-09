cmake_minimum_required(VERSION 3.14)
project(main_tests CXX)

set(HOME_ANTHILL_CORE_SRC "${CMAKE_CURRENT_LIST_DIR}/../../libraries/HomeAnthillCore/src")
set(HOME_ANTHILL_DISPLAY_SRC "${CMAKE_CURRENT_LIST_DIR}/../../libraries/HomeAnthillDisplay/src")
include_directories("${HOME_ANTHILL_CORE_SRC}" "${HOME_ANTHILL_DISPLAY_SRC}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# GoogleTest — fetched at configure time, no system install required.
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG        v1.14.0
)
# Prevent GoogleTest from overriding our compiler/linker settings on Windows.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

FetchContent_Declare(
  arduinojson
  GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
  GIT_TAG        v7.4.2
)
FetchContent_MakeAvailable(arduinojson)

# ---------------------------------------------------------------------------
# Test executable: storage
# ---------------------------------------------------------------------------
add_executable(test_storage
  test_storage.cpp
  ${HOME_ANTHILL_CORE_SRC}/storage.cpp
)

# Mock headers MUST come before any system path so that #include <Arduino.h>
# resolves to our stub and not the real ESP32 SDK (which is not present on
# the host anyway).
target_include_directories(test_storage PRIVATE
  mocks   # provides Arduino.h, Preferences.h stubs
  ..      # local device headers and configuration
)

target_link_libraries(test_storage
  GTest::gtest_main
  ArduinoJson
)

# ---------------------------------------------------------------------------
# Test executable: registration
# ---------------------------------------------------------------------------
add_executable(test_registration
  test_registration.cpp

  ${HOME_ANTHILL_CORE_SRC}/registration.cpp
  ${HOME_ANTHILL_CORE_SRC}/storage.cpp       # shared registration calls storage_set_uuid / storage_set_features
)

target_include_directories(test_registration PRIVATE
  mocks   # Arduino.h, Preferences.h, WiFi.h, WiFiClientSecure.h, HTTPClient.h stubs
  ..      # local device headers and configuration
)

target_link_libraries(test_registration
  GTest::gtest_main
  ArduinoJson
)

# ---------------------------------------------------------------------------
# Test executable: mqtt_handler
# ---------------------------------------------------------------------------
add_executable(test_mqtt_handler
  test_mqtt_handler.cpp

  ${HOME_ANTHILL_CORE_SRC}/mqtt.cpp
  ${HOME_ANTHILL_CORE_SRC}/signing.cpp
)

target_compile_definitions(test_mqtt_handler PRIVATE HOME_ANTHILL_HOST_TEST)

target_include_directories(test_mqtt_handler PRIVATE
  mocks   # Arduino.h, WiFi.h, PubSubClient.h stubs
  ..      # local device headers and configuration
)

target_link_libraries(test_mqtt_handler
  GTest::gtest_main
  ArduinoJson
)

# ---------------------------------------------------------------------------
# Test executable: display
# ---------------------------------------------------------------------------
add_executable(test_display
  test_display.cpp
  ${HOME_ANTHILL_DISPLAY_SRC}/display.cpp
)

target_compile_definitions(test_display PRIVATE HOME_ANTHILL_TEST_OLED_DISPLAY)

target_include_directories(test_display PRIVATE
  mocks   # Arduino.h, Wire.h, Adafruit_GFX.h, Adafruit_SSD1306.h stubs
  ..      # local device headers and configuration
)

target_link_libraries(test_display
  GTest::gtest_main
  ArduinoJson
)

# ---------------------------------------------------------------------------
# Test executable: temp_sensor
# ---------------------------------------------------------------------------
add_executable(test_temp_sensor
  test_temp_sensor.cpp
  temp_sensor_wrapper.cpp
)

target_include_directories(test_temp_sensor PRIVATE
  mocks   # Arduino.h, Wire.h, Adafruit_I2CDevice.h, Adafruit_MCP9600.h stubs
  ..      # local device headers and configuration
)

target_link_libraries(test_temp_sensor
  GTest::gtest_main
)

# Verify the default, disabled, and custom deviation settings independently.
foreach(percent IN ITEMS 0 20 30)
  add_executable(test_temp_sensor_${percent} test_temp_sensor.cpp temp_sensor_wrapper.cpp)
  target_include_directories(test_temp_sensor_${percent} PRIVATE mocks ..)
  target_compile_definitions(test_temp_sensor_${percent} PRIVATE
    HOME_ANTHILL_TEST_TEMP_VALID_MAX_DEVIATION_PERCENT=${percent})
  target_link_libraries(test_temp_sensor_${percent} GTest::gtest_main)
endforeach()

# ---------------------------------------------------------------------------
# Test executable: controller
#
# controller.cpp calls Serial.println(error.f_str()); where error is
# ArduinoJson::DeserializationError.  f_str() is only available when
# ARDUINOJSON_ENABLE_PROGMEM=1.  Setting only this flag (rather than the
# full ARDUINO macro) avoids pulling in Arduino-specific String/Printable
# paths that conflict with the host std::string alias.
# mocks/avr/pgmspace.h satisfies ArduinoJson's <avr/pgmspace.h> include when
# ARDUINO is not defined.
# ---------------------------------------------------------------------------
add_executable(test_controller
  test_controller.cpp
  ../controller.cpp
  ${HOME_ANTHILL_CORE_SRC}/storage.cpp       # get_setpoint/get_tolerance call storage_get_feature_values

  ${HOME_ANTHILL_CORE_SRC}/mqtt.cpp
  ${HOME_ANTHILL_CORE_SRC}/signing.cpp
)

target_include_directories(test_controller PRIVATE
  mocks   # Arduino.h, Preferences.h, PubSubClient.h, avr/pgmspace.h stubs
  ..      # local device headers and configuration
)

target_compile_definitions(test_controller PRIVATE ARDUINOJSON_ENABLE_PROGMEM=1 HOME_ANTHILL_HOST_TEST)

target_link_libraries(test_controller
  GTest::gtest_main
  ArduinoJson
)

# ---------------------------------------------------------------------------
# Test executable: main_ino
#
# thermostat.ino is compiled as C++ via main_ino_wrapper.cpp.
# All external dependencies (HomeAnthillCore networking and registration,
# storage, temp_sensor, display, controller) are replaced by stubs defined
# inside test_main_ino.cpp itself, with feature definitions linked from ../device_features.cpp.
# setup() and loop() compile and link but are never called by the tests.
# ---------------------------------------------------------------------------
function(configure_main_ino_test target operating_mode)
  target_sources(${target} PRIVATE ../device_features.cpp)

  target_compile_definitions(${target} PRIVATE
    HOME_ANTHILL_TEST_OLED_DISPLAY
    OPERATING_MODE=${operating_mode}
  )

  target_sources(${target} PRIVATE ${HOME_ANTHILL_CORE_SRC}/signing.cpp)
  target_compile_definitions(${target} PRIVATE HOME_ANTHILL_HOST_TEST)

  target_include_directories(${target} PRIVATE
    mocks   # Arduino.h, WiFi.h, WiFiClientSecure.h, PubSubClient.h, TimeAlarms.h stubs
    ..      # local device headers and configuration
            # temp_sensor.h, controller.h, secrets.h
  )

  target_link_libraries(${target}
    GTest::gtest_main
    ArduinoJson
  )
endfunction()

add_executable(test_main_ino
  test_main_ino.cpp
  main_ino_wrapper.cpp   # thin .cpp that #includes thermostat.ino
)
configure_main_ino_test(test_main_ino 0)
target_compile_definitions(test_main_ino PRIVATE
  HOME_ANTHILL_TEST_COOLING_SHORT_RISE_CHECK_SECONDS=120 HOME_ANTHILL_TEST_COOLING_WIDE_RISE_CHECK_SECONDS=600)

add_executable(test_main_ino_heat
  test_main_ino.cpp
  main_ino_wrapper.cpp
)
configure_main_ino_test(test_main_ino_heat 1)

# Exercise each disabled-check combination against the same control-loop tests.
foreach(variant IN ITEMS no_short no_wide no_rise_checks)
  add_executable(test_main_ino_${variant} test_main_ino.cpp main_ino_wrapper.cpp)
  configure_main_ino_test(test_main_ino_${variant} 0)
endforeach()
target_compile_definitions(test_main_ino_no_short PRIVATE
  HOME_ANTHILL_TEST_COOLING_SHORT_RISE_CHECK_SECONDS=0 HOME_ANTHILL_TEST_COOLING_WIDE_RISE_CHECK_SECONDS=600)
target_compile_definitions(test_main_ino_no_wide PRIVATE
  HOME_ANTHILL_TEST_COOLING_SHORT_RISE_CHECK_SECONDS=120 HOME_ANTHILL_TEST_COOLING_WIDE_RISE_CHECK_SECONDS=0)
target_compile_definitions(test_main_ino_no_rise_checks PRIVATE
  HOME_ANTHILL_TEST_COOLING_SHORT_RISE_CHECK_SECONDS=0 HOME_ANTHILL_TEST_COOLING_WIDE_RISE_CHECK_SECONDS=0)

add_executable(test_main_ino_no_fan_delay test_main_ino.cpp main_ino_wrapper.cpp)
configure_main_ino_test(test_main_ino_no_fan_delay 0)
target_compile_definitions(test_main_ino_no_fan_delay PRIVATE
  HOME_ANTHILL_TEST_COOLING_SHORT_RISE_CHECK_SECONDS=0 HOME_ANTHILL_TEST_COOLING_WIDE_RISE_CHECK_SECONDS=0
  HOME_ANTHILL_TEST_FAN_TURN_OFF_DELAY_SECONDS=0)

# ---------------------------------------------------------------------------
# Register tests with CTest
# ---------------------------------------------------------------------------
enable_testing()
add_test(NAME storage_tests       COMMAND test_storage)
add_test(NAME registration_tests  COMMAND test_registration)
add_test(NAME mqtt_handler_tests  COMMAND test_mqtt_handler)
add_test(NAME display_tests       COMMAND test_display)
add_test(NAME temp_sensor_tests   COMMAND test_temp_sensor)
add_test(NAME controller_tests    COMMAND test_controller)
add_test(NAME main_ino_tests      COMMAND test_main_ino)
add_test(NAME main_ino_heat_tests COMMAND test_main_ino_heat)
add_test(NAME main_ino_no_short_tests COMMAND test_main_ino_no_short)
add_test(NAME main_ino_no_wide_tests COMMAND test_main_ino_no_wide)
add_test(NAME main_ino_no_rise_checks_tests COMMAND test_main_ino_no_rise_checks)
add_test(NAME main_ino_no_fan_delay_tests COMMAND test_main_ino_no_fan_delay)

foreach(percent IN ITEMS 0 20 30)
  add_test(NAME temp_sensor_${percent}_tests COMMAND test_temp_sensor_${percent})
endforeach()
