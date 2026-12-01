#pragma once
#include <stdint.h>
#include "core/app.h"

// Fills the app with realistic data around `g_base_utc` (UTC seconds).
void demo_data(clawd::App &a, int64_t g_base_utc);
