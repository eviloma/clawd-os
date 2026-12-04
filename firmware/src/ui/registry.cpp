// App registry (names, colours, icons, live hints) and the app list (D-13).
#include <stdio.h>
#include "core/fmt.h"
#include "screens.h"
#include "shell.h"
#include "theme.h"
#include "widgets.h"

namespace ui {

using namespace clawd;

static const AppInfo kApps[] = {
    {ScreenId::Home, "Clawd", col::clawd, LV_SYMBOL_HOME},
    {ScreenId::Limits, "Ліміти", col::clawd, LV_SYMBOL_BATTERY_2},
    {ScreenId::Notify, "Сповіщення", col::yellow, LV_SYMBOL_BELL},
    {ScreenId::Clock, "Годинник і погода", col::blue, LV_SYMBOL_EYE_OPEN},
    {ScreenId::Focus, "Фокус", col::red, LV_SYMBOL_PLAY},
    {ScreenId::Todo, "Справи", col::green, LV_SYMBOL_OK},
    {ScreenId::Calendar, "Календар", col::peach, LV_SYMBOL_LIST},
    {ScreenId::Stats, "Статистика", col::accent, LV_SYMBOL_UP},
    {ScreenId::Care, "Догляд", col::pink, LV_SYMBOL_CHARGE},
    {ScreenId::Games, "Ігри", col::teal, LV_SYMBOL_SHUFFLE},
    {ScreenId::Oracle, "Рандомайзери", col::yellow, LV_SYMBOL_REFRESH},
    {ScreenId::Settings, "Налаштування", col::muted, LV_SYMBOL_SETTINGS},
    {ScreenId::Session, "Сесія", col::clawd, LV_SYMBOL_LOOP},
    {ScreenId::Project, "Проєкт", col::green, LV_SYMBOL_UPLOAD},
    {ScreenId::Drinks, "Напої", col::blue, LV_SYMBOL_TINT},
    {ScreenId::Diary, "Щоденник", col::peach, LV_SYMBOL_EDIT},
    {ScreenId::Rates, "Курс", col::yellow, LV_SYMBOL_BARS},
};
static_assert(sizeof(kApps) / sizeof(kApps[0]) == clawd::kScreenCount, "every ScreenId needs a registry entry");

const AppInfo &app_info(ScreenId id) {
    for (auto &a : kApps)
        if (a.id == id) return a;
    return kApps[0];
}

std::string app_hint(const App &a, ScreenId id) {
    char b[48];
    switch (id) {
        case ScreenId::Home: {
            Emotion e = a.eco.emotion();
            return e == Emotion::Sleep ? "спить" : e == Emotion::Sad ? "сумує" : e == Emotion::Happy ? "радий" : "вдома";
        }
        case ScreenId::Limits:
            if (!a.limits.five_hour.valid) return "—";
            snprintf(b, sizeof b, "%.0f%%", a.limits.five_hour.pct);
            return b;
        case ScreenId::Notify:
            if (a.unread_events) {
                snprintf(b, sizeof b, "%d нових", a.unread_events);
                return b;
            }
            return a.events.empty() ? "" : "переглянуто";
        case ScreenId::Clock:
            if (!a.weather.valid) return a.sys.time_valid ? hhmm(a.local) : "";
            snprintf(b, sizeof b, "%.0f°", a.weather.temp);
            return b;
        case ScreenId::Focus:
            if (a.pomo.phase == FocusPhase::Idle) return "25 хв";
            return duration_short(a.pomo.left(a.now));
        case ScreenId::Todo: {
            int done = 0;
            for (auto &t : a.todos) done += t.done;
            snprintf(b, sizeof b, "%d/%d", done, (int)a.todos.size());
            return b;
        }
        case ScreenId::Calendar:
            for (auto &e : a.cal.events)
                if (e.start > a.now && !e.all_day) return hhmm(to_local(e.start, a.settings.tz));
            return "";
        case ScreenId::Stats:
            snprintf(b, sizeof b, "рів. %d", a.eco.level());
            return b;
        case ScreenId::Care:
            if (a.pet.food < 30) return "голодний";
            if (a.pet.mood < 30) return "сумує";
            if (a.pet.energy < 20) return "втомився";
            snprintf(b, sizeof b, "%u печ.", a.pet.cookies);
            return b;
        case ScreenId::Games:
            snprintf(b, sizeof b, "%d/10", a.pet.game_cookies_today);
            return b;
        case ScreenId::Session:
            if (!a.sys.bridge || a.session_stats.mode == ClaudeMode::Unknown) return "";
            return lower_first(mode_name(a.session_stats.mode));
        case ScreenId::Project:
            if (!a.project.valid) return "";
            if (a.project.ci == CiState::Failing) return "CI впав";
            if (a.project.ahead) {
                snprintf(b, sizeof b, "%u не запушено", (unsigned)a.project.ahead);
                return b;
            }
            return utf8_ellipsize(a.project.branch, 12);
        case ScreenId::Drinks:
            snprintf(b, sizeof b, "%d/%d", a.drinks.count[(int)Drink::Water], a.drinks.goal[(int)Drink::Water]);
            return b;
        case ScreenId::Rates:
            if (!a.rates.items[0].valid) return "";
            return "$ " + rate_text(a.rates.items[0]);
        default:
            return "";
    }
}

std::unique_ptr<Screen> make_screen(ScreenId id, App &a) {
    switch (id) {
        case ScreenId::Home: return make_home(a);
        case ScreenId::Limits: return make_limits(a);
        case ScreenId::Notify: return make_notify(a);
        case ScreenId::Clock: return make_clock(a);
        case ScreenId::Focus: return make_focus(a);
        case ScreenId::Todo: return make_todo(a);
        case ScreenId::Calendar: return make_calendar(a);
        case ScreenId::Stats: return make_stats(a);
        case ScreenId::Care: return make_care(a);
        case ScreenId::Games: return make_games(a);
        case ScreenId::Oracle: return make_oracle(a);
        case ScreenId::Settings: return make_settings(a);
        case ScreenId::Session: return make_session(a);
        case ScreenId::Project: return make_project(a);
        case ScreenId::Drinks: return make_drinks(a);
        case ScreenId::Diary: return make_diary(a);
        case ScreenId::Rates: return make_rates(a);
        default: return make_home(a);
    }
}

// ================================================================ App list (D-13)

namespace {

class AppListScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override {
        root = r;
        title(root, "Застосунки");
        list_ = panel(root, 0, 50, 290, 154);
        lv_obj_add_flag(list_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(list_, LV_OBJ_FLAG_CLICKABLE);  // scrolling starts only on a clickable object
        lv_obj_set_scroll_dir(list_, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(list_, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(list_, 4, 0);
        lv_obj_set_style_pad_left(list_, 10, 0);
        lv_obj_add_event_cb(list_, scroll_cb, LV_EVENT_SCROLL, this);
        for (int i = 0; i < kScreenCount; i++) {
            const AppInfo &inf = kApps[i];
            lv_obj_t *row = box(list_, 0, 0, 272, 40, col::card, 12);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
            lv_obj_set_style_bg_color(row, c(col::card2), LV_STATE_PRESSED);
            lv_obj_add_event_cb(row, open_cb, LV_EVENT_CLICKED, this);
            lv_obj_set_user_data(row, (void *)(intptr_t)i);
            icon_tile(row, 4, 4, 32, inf.color, inf.symbol);
            label(row, inf.name, F14, col::ink, 46, 11);
            lv_obj_t *h = label_box(row, "", F12, col::muted, 170, 13, 94, LV_TEXT_ALIGN_RIGHT);
            hints_[i] = h;
        }
        // scroll track + arrows (resistive touch friendly)
        track_ = box(root, 302, 80, 4, 94, col::card, 2);
        thumb_ = box(track_, 0, 0, 4, 30, col::clawd, 2);
        button(root, LV_SYMBOL_UP, 288, 46, 30, 28, col::card, col::ink, up_cb, this, &lv_font_montserrat_14);
        button(root, LV_SYMBOL_DOWN, 288, 178, 30, 28, col::card, col::ink, down_cb, this, &lv_font_montserrat_14);
    }

    void update() override {
        for (int i = 0; i < kScreenCount; i++) set_text(hints_[i], app_hint(app, kApps[i].id));
        sync_thumb();
    }

    void sync_thumb() {
        int y = lv_obj_get_scroll_y(list_);
        int total = lv_obj_get_scroll_bottom(list_) + y;
        int pos = total > 0 ? y * (94 - 30) / total : 0;
        lv_obj_set_y(thumb_, pos);
    }

    static void scroll_cb(lv_event_t *e) { static_cast<AppListScreen *>(lv_event_get_user_data(e))->sync_thumb(); }
    static void up_cb(lv_event_t *e) {
        auto *s = static_cast<AppListScreen *>(lv_event_get_user_data(e));
        lv_obj_scroll_by_bounded(s->list_, 0, 132, LV_ANIM_ON);
    }
    static void down_cb(lv_event_t *e) {
        auto *s = static_cast<AppListScreen *>(lv_event_get_user_data(e));
        lv_obj_scroll_by_bounded(s->list_, 0, -132, LV_ANIM_ON);
    }
    static void open_cb(lv_event_t *e) {
        auto *s = static_cast<AppListScreen *>(lv_event_get_user_data(e));
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        Shell *sh = s->shell;
        defer([sh, i]() { sh->go(kApps[i].id); });
    }

private:
    lv_obj_t *list_ = nullptr, *track_ = nullptr, *thumb_ = nullptr;
    lv_obj_t *hints_[kScreenCount] = {};
};

}  // namespace

std::unique_ptr<Screen> make_app_list(App &a) { return std::unique_ptr<Screen>(new AppListScreen(a)); }

}  // namespace ui
