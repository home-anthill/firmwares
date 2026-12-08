#pragma once

#include "registration.h"

namespace ha {

// Call from the sketch after loading its registered UUID and after Wi-Fi reconnects.
// The config strings must remain valid for the lifetime of the sketch.
void schedule_network_report(const char* device_uuid, const RegistrationConfig& config);

}  // namespace ha
