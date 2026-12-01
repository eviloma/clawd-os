// Edge-case data for the UI lint: everything empty, and everything at its
// longest / largest. Used by the scripted simulator (sim_main.cpp).
#pragma once
#include "core/app.h"

void data_empty(clawd::App &a);
void data_extreme(clawd::App &a, int64_t now);
