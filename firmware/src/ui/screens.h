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
std::unique_ptr<Screen> make_photo(clawd::App &a);
std::unique_ptr<Screen> make_music(clawd::App &a);
std::unique_ptr<Screen> make_alarm(clawd::App &a);
std::unique_ptr<Screen> make_pcmon(clawd::App &a);
std::unique_ptr<Screen> make_settings(clawd::App &a);

}  // namespace ui
