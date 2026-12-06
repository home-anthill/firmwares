#pragma once

#include "../config.h"

// Select connectivity for this host-test variant after loading firmware settings.
#undef ONLINE_FEATURES_ENABLED
#define ONLINE_FEATURES_ENABLED TEST_ONLINE_FEATURES_ENABLED
