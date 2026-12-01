// UI lint for the simulator: walks the LVGL object tree and reports layout
// problems a person would notice on the device (clipped or cut text, overlaps,
// small touch targets, missing glyphs, lists that cannot scroll).
#pragma once
#include <lvgl.h>
#include <string>
#include <vector>

namespace lint {

struct Issue {
    std::string screen, kind, detail;
};

// Checks the active screen and the top layer; returns the new issues.
std::vector<Issue> run(const std::string &screen);
// All issues found so far (deduplicated by screen + kind + detail).
const std::vector<Issue> &all();
void print_summary();

}  // namespace lint
