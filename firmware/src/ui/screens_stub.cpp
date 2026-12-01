// Temporary placeholders while the screens are being written.
#include "screens.h"
#include "theme.h"
#include "widgets.h"

namespace ui {
namespace {
class Stub : public Screen {
public:
    Stub(clawd::App &a, const char *t) : Screen(a), t_(t) {}
    void build(lv_obj_t *r) override {
        root = r;
        title(root, t_);
    }
    const char *t_;
};
}  // namespace
#define STUB(fn, t) \
    std::unique_ptr<Screen> fn(clawd::App &a) { return std::unique_ptr<Screen>(new Stub(a, t)); }
STUB(make_clock, "Годинник")
STUB(make_focus, "Фокус")
STUB(make_todo, "Справи")
STUB(make_calendar, "Календар")
STUB(make_stats, "Статистика")
STUB(make_care, "Догляд")
STUB(make_games, "Ігри")
STUB(make_oracle, "Рандомайзери")
STUB(make_photo, "Фоторамка")
STUB(make_music, "Музика")
STUB(make_alarm, "Будильник")
STUB(make_pcmon, "Монітор ПК")
STUB(make_settings, "Налаштування")
std::unique_ptr<Screen> make_first_run(clawd::App &a) { return std::unique_ptr<Screen>(new Stub(a, "Привіт")); }
}  // namespace ui
