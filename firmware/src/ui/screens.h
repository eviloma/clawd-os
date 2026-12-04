// Factories of all screens (implemented in screens_*.cpp).
#pragma once
#include <memory>
#include "screen.h"

namespace ui {

std::unique_ptr<Screen> make_home(clawd::App &a);
std::unique_ptr<Screen> make_limits(clawd::App &a);
std::unique_ptr<Screen> make_notify(clawd::App &a);
std::unique_ptr<Screen> make_clock(clawd::App &a);
std::unique_ptr<Screen> make_focus(clawd::App &a);
std::unique_ptr<Screen> make_todo(clawd::App &a);
std::unique_ptr<Screen> make_calendar(clawd::App &a);
std::unique_ptr<Screen> make_stats(clawd::App &a);
std::unique_ptr<Screen> make_care(clawd::App &a);
std::unique_ptr<Screen> make_games(clawd::App &a);
std::unique_ptr<Screen> make_oracle(clawd::App &a);
std::unique_ptr<Screen> make_settings(clawd::App &a);
std::unique_ptr<Screen> make_session(clawd::App &a);
std::unique_ptr<Screen> make_project(clawd::App &a);
std::unique_ptr<Screen> make_drinks(clawd::App &a);
std::unique_ptr<Screen> make_diary(clawd::App &a);
std::unique_ptr<Screen> make_rates(clawd::App &a);

}  // namespace ui
