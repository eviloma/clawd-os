// Clock & weather (D-11), Pomodoro (D-12), Calendar (D-18), Alarm (D-29).
#include <stdio.h>
#include "clawd.h"
#include "core/fmt.h"
#include "room.h"
#include "screens.h"
#include "theme.h"
#include "widgets.h"

namespace ui {

using namespace clawd;

namespace {

// ================================================================ Clock & weather

void umbrella(lv_obj_t *p, int x, int y) {
    arc_shape(p, x, y, 56, 180, 360, 10, col::blue);
    box(p, x + 27, y + 26, 3, 34, col::muted, 1);
    arc_shape(p, x + 21, y + 52, 9, 0, 180, 3, col::muted);
}

class ClockScreen : public Screen {
public:
    using Screen::Screen;
    bool status_bar() const override { return false; }

    void build(lv_obj_t *r) override {
        root = r;
        time_ = label(root, "", F54, col::ink, 12, 10);
        date_ = label(root, "", F12, col::muted, 14, 72);
        temp_ = label_box(root, "", F30, col::ink, 180, 16, 128, LV_TEXT_ALIGN_RIGHT);
        desc_ = label_box(root, "", F12, col::muted, 150, 52, 158, LV_TEXT_ALIGN_RIGHT);
        next_ = label_box(root, "", F12, col::muted, 150, 68, 158, LV_TEXT_ALIGN_RIGHT);
        scene_ = panel(root, 0, 92, W, 148);
    }

    void update() override {
        set_text(time_, app.sys.time_valid ? hhmm(app.local) : "--:--");
        set_text(date_, app.sys.time_valid ? date_long(app.local) : "час ще не синхронізовано");
        const Weather &w = app.weather;
        char b[64];
        if (w.valid) {
            snprintf(b, sizeof b, "%.0f°", w.temp);
            set_text(temp_, b);
            set_text(desc_, weather_text(w.code));
            if (w.next_hour >= 0) {
                // longest form that fits: "далі: дощ, 3° о 18:00" → "о 18:00: дощ" → "о 18:00: 3°"
                std::string desc = lower_first(weather_text(w.next_code));
                char t2[64], t3[32];
                snprintf(b, sizeof b, "далі: %s, %.0f° о %02d:00", desc.c_str(), w.next_temp, w.next_hour);
                snprintf(t2, sizeof t2, "о %02d:00: %s", w.next_hour, desc.c_str());
                snprintf(t3, sizeof t3, "о %02d:00: %.0f°", w.next_hour, w.next_temp);
                set_text(next_, fits(F12, b, 158) ? b : fits(F12, t2, 158) ? t2 : t3);
            }
            if (app.now - w.at > 3 * 3600) set_text(next_, "станом на " + hhmm(to_local(w.at, app.settings.tz)));
        } else {
            set_text(temp_, "");
            set_text(desc_, app.sys.wifi ? "погода завантажується" : "немає Wi-Fi");
            set_text(next_, "");
        }
        char key[48];
        snprintf(key, sizeof key, "%d|%d|%d|%d|%d", w.valid ? w.code : -1, (int)w.temp, app.outfit(), (int)sky_for(app),
                 (int)app.season());
        if (key != key_) {
            key_ = key;
            rebuild_scene();
        }
    }

    void rebuild_scene() {
        cv_.reset();
        lv_obj_clean(scene_);
        const Weather &w = app.weather;
        box(scene_, 0, 98, W, 50, col::floor);
        build_window(scene_, app, 236, 4, 70, 58);
        WeatherKind k = w.valid ? weather_kind(w.code) : WeatherKind::Unknown;
        bool rain = k == WeatherKind::Rain || k == WeatherKind::Drizzle || k == WeatherKind::Storm;
        int outfit = app.pet.outfit;  // owner's choice wins (D-32)
        if (outfit < 0 && w.valid) {
            if (w.temp <= 3) outfit = 1;                                                 // scarf
            else if (k == WeatherKind::Clear && w.temp >= 22 && w.is_day) outfit = 3;  // sunglasses
            else outfit = app.outfit();
        }
        if (rain) umbrella(scene_, 18, 0);
        cv_.reset(new ClawdView(scene_, 22, 30, 62));
        cv_->set_outfit(outfit);
        cv_->set_emotion(rain || (w.valid && w.temp < -5) ? Emotion::Normal : Emotion::Happy);
        cv_->set_pose(rain ? Pose::Wave : Pose::Stand);
        cv_->set_bob(true);
        bubble(scene_, weather_advice(w), 100, 22, 140, col::card, col::ink, 12);
    }

private:
    lv_obj_t *time_ = nullptr, *date_ = nullptr, *temp_ = nullptr, *desc_ = nullptr, *next_ = nullptr;
    lv_obj_t *scene_ = nullptr;
    std::unique_ptr<ClawdView> cv_;
    std::string key_;
};

// ================================================================ Pomodoro

class FocusScreen : public Screen {
public:
    using Screen::Screen;
    bool status_bar() const override { return false; }

    void build(lv_obj_t *r) override {
        root = r;
        time_ = label_box(root, "", F54, col::ink, 0, 8, W, LV_TEXT_ALIGN_CENTER);
        phase_ = label_box(root, "", F12, col::clawd, 0, 66, W, LV_TEXT_ALIGN_CENTER);
        scene_ = panel(root, 0, 82, W, 76);
        bar_ = bar(root, 40, 160, 240, 10, col::card2, col::clawd);
        btns_ = panel(root, 0, 176, W, 34);
    }

    std::string phase_text() const {
        char b[48];
        switch (app.pomo.phase) {
            case FocusPhase::Focus:
                snprintf(b, sizeof b, "ФОКУС · %d / 4%s", app.pomo.done_in_cycle + 1, app.pomo.paused ? " · ПАУЗА" : "");
                return b;
            case FocusPhase::ShortBreak:
                return app.pomo.paused ? "ПЕРЕРВА ЗАКІНЧИЛАСЬ" : "ПЕРЕРВА · ВІДПОЧИНЬ";
            case FocusPhase::LongBreak:
                return app.pomo.paused ? "ПЕРЕРВА ЗАКІНЧИЛАСЬ" : "ДОВГА ПЕРЕРВА";
            default:
                snprintf(b, sizeof b, "%d ХВ ФОКУСУ · %d ПЕРЕРВА", app.settings.focus_min, app.settings.short_break_min);
                return b;
        }
    }

    void update() override {
        const Pomodoro &p = app.pomo;
        int left = p.phase == FocusPhase::Idle ? app.settings.focus_min * 60 : p.left(app.now);
        char b[16];
        snprintf(b, sizeof b, "%d:%02d", left / 60, left % 60);
        set_text(time_, b);
        bool brk = p.phase == FocusPhase::ShortBreak || p.phase == FocusPhase::LongBreak;
        uint32_t accent = brk ? col::teal : col::clawd;
        set_text(phase_, phase_text());
        lv_obj_set_style_text_color(phase_, c(accent), 0);
        bar_set(bar_, (int)(p.progress(app.now) * 1000), accent);
        int state = (int)p.phase * 2 + (p.paused ? 1 : 0);
        if (state != state_) {
            state_ = state;
            rebuild(brk);
        }
    }

    void rebuild(bool brk) {
        cv_.reset();
        lv_obj_clean(scene_);
        lv_obj_clean(btns_);
        const Pomodoro &p = app.pomo;
        if (brk) {
            cv_.reset(new ClawdView(scene_, 104, 0, 62));
            cv_->set_emotion(p.paused ? Emotion::Surprised : Emotion::Happy);
            cv_->set_pose(Pose::Sit);
            prop_mug(scene_, 190, 40, col::teal);
        } else {
            cv_.reset(new ClawdView(scene_, 76, 0, 62));
            cv_->set_emotion(p.phase == FocusPhase::Idle ? Emotion::Normal : p.paused ? Emotion::Tired : Emotion::Happy);
            cv_->set_pose(p.phase == FocusPhase::Focus && !p.paused ? Pose::Work : Pose::Stand);
            lv_obj_t *lid = box(scene_, 164, 26, 56, 36, col::surface2, 5);
            box(lid, 4, 4, 48, 28, p.phase == FocusPhase::Focus && !p.paused ? col::accent : col::crust, 2, LV_OPA_70);
            box(scene_, 156, 62, 72, 6, col::card2, 3);
        }
        cv_->set_bob(!p.paused);
        auto add = [&](const char *t, int x, int w, uint32_t bg, uint32_t fg, lv_event_cb_t cb) {
            button(btns_, t, x, 0, w, 32, bg, fg, cb, this, F14);
        };
        if (p.phase == FocusPhase::Idle) {
            add("Почати", 100, 120, col::clawd, col::bg, start_cb);
        } else if (p.paused && brk) {
            add("До роботи", 70, 120, col::clawd, col::bg, resume_cb);
            add(LV_SYMBOL_REFRESH, 200, 50, col::card, col::ink, reset_cb);
        } else {
            add(p.paused ? LV_SYMBOL_PLAY : LV_SYMBOL_PAUSE, 70, 80, col::card, col::ink, pause_cb);
            add(brk ? "Пропустити" : "Перерва", 160, 90, col::card, col::muted, skip_cb);
            add(LV_SYMBOL_REFRESH, 20, 40, col::card, col::muted, reset_cb);
        }
    }

    static FocusScreen *self(lv_event_t *e) { return static_cast<FocusScreen *>(lv_event_get_user_data(e)); }
    static void start_cb(lv_event_t *e) { self(e)->app.focus_start(); }
    static void pause_cb(lv_event_t *e) { self(e)->app.focus_pause(); }
    static void reset_cb(lv_event_t *e) { self(e)->app.focus_reset(); }
    static void resume_cb(lv_event_t *e) { self(e)->app.focus_start(); }
    static void skip_cb(lv_event_t *e) {
        App &a = self(e)->app;
        if (a.pomo.phase == FocusPhase::Focus) a.focus_break();
        else a.focus_start();
    }

private:
    lv_obj_t *time_ = nullptr, *phase_ = nullptr, *scene_ = nullptr, *bar_ = nullptr, *btns_ = nullptr;
    std::unique_ptr<ClawdView> cv_;
    int state_ = -1;
};

// ================================================================ Calendar (Clawd-secretary)

class CalendarScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override {
        root = r;
        content_ = panel(root, 0, 20, W, 186);
    }

    void update() override {
        char key[64];
        snprintf(key, sizeof key, "%d|%lld|%lld|%d", (int)app.cal.events.size(), (long long)app.cal.at,
                 (long long)(app.now / 60), app.cal.ok);
        if (key == key_) return;
        key_ = key;
        cv_.reset();
        lv_obj_clean(content_);
        const CalEvent *next = nullptr;
        std::vector<const CalEvent *> today, tomorrow;
        int day = app.local_day();
        for (auto &e : app.cal.events) {
            if (e.end <= app.now) continue;
            DateTime d = to_local(e.start, app.settings.tz);
            int eday = (int)days_from_civil(d.year, d.mon, d.day);
            if (!next && !e.all_day && e.start >= app.now - 300) {
                next = &e;
                continue;
            }
            if (eday <= day) today.push_back(&e);
            else if (eday == day + 1) tomorrow.push_back(&e);
        }
        if (app.settings.ics_url.empty() || (!next && today.empty() && tomorrow.empty())) {
            cv_.reset(new ClawdView(content_, 116, 4, 60));
            cv_->set_emotion(Emotion::Happy);
            cv_->set_pose(Pose::Wave);
            if (app.settings.ics_url.empty())
                empty_state(content_, 74, "Календар не під'єднано", "Додай ICS-посилання на clawd.local, вкладка «Дані».");
            else
                empty_state(content_, 74, "Вільний день!", app.cal.ok ? "Подій до завтра немає." : "Не вдалось завантажити календар.");
            return;
        }
        int y = 4;
        if (next) {
            int64_t in = next->start - app.now;
            bool soon = in <= 300;
            lv_obj_t *card = box(content_, 10, y, 300, 84, col::card, 16);
            if (soon) {
                lv_obj_set_style_border_width(card, 2, 0);
                lv_obj_set_style_border_color(card, c(col::yellow), 0);
            }
            label(card, "Наступна подія", F12, col::muted, 12, 8);
            user_text(label_box(card, utf8_ellipsize(next->title, 28).c_str(), F16, col::ink, 12, 24, 200));
            std::string where = hhmm(to_local(next->start, app.settings.tz)) + "–" + hhmm(to_local(next->end, app.settings.tz));
            if (!next->location.empty()) where += " · " + utf8_ellipsize(next->location, 14);
            user_text(label_box(card, where.c_str(), F12, col::muted, 12, 48, 200));
            std::string cd;
            if (in <= 0) cd = "зараз";
            else if (in < 3600) cd = std::to_string((in + 59) / 60) + " хв";
            else if (in < 86400) cd = std::to_string(in / 3600) + " год";
            else cd = std::to_string(in / 86400) + " дн";
            label_box(card, cd.c_str(), F30, soon ? col::yellow : col::clawd, 196, 40, 96, LV_TEXT_ALIGN_RIGHT);
            // Clawd the secretary holding a clock
            cv_.reset(new ClawdView(card, 236, -6, 36));
            cv_->set_emotion(soon ? Emotion::Surprised : Emotion::Happy);
            cv_->set_pose(Pose::HoldUp);
            lv_obj_t *clk = circle(card, 258, 8, 8, col::paper);
            box(clk, 7, 3, 2, 6, col::brown, 1);
            box(clk, 7, 7, 5, 2, col::brown, 1);
            y += 92;
        }
        auto section = [&](const char *name, const std::vector<const CalEvent *> &list) {
            if (list.empty() || y > 170) return;
            label(content_, name, F12, col::muted, 14, y);
            y += 18;
            for (auto *e : list) {
                if (y > 168) break;
                std::string t = e->all_day ? std::string("весь день") : hhmm(to_local(e->start, app.settings.tz));
                lv_obj_t *row = box(content_, 10, y, 300, 26, col::card, 10);
                label(row, t.c_str(), F12, col::accent, 10, 5);
                user_text(label_box(row, utf8_ellipsize(e->title, 30).c_str(), F12, col::ink, 80, 5, 210));
                y += 30;
            }
        };
        section("Далі сьогодні", today);
        section("Завтра", tomorrow);
        if (!app.cal.ok && app.cal.at) {
            label(content_, ("станом на " + hhmm(to_local(app.cal.at, app.settings.tz))).c_str(), F12, col::muted, 200, 170);
        }
    }

private:
    lv_obj_t *content_ = nullptr;
    std::unique_ptr<ClawdView> cv_;
    std::string key_;
};

// ================================================================ Alarm

class AlarmScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override {
        root = r;
        content_ = panel(root, 0, 20, W, 186);
        show_list();
    }

    void update() override {
        if (editing_ >= 0) return;
        char key[64];
        snprintf(key, sizeof key, "%d|%lld", (int)app.alarms.size(), (long long)app.next_alarm());
        std::string k = key;
        for (auto &a : app.alarms) k += std::to_string(a.enabled);
        if (k != key_) {
            key_ = k;
            show_list();
        }
    }

    void show_list() {
        editing_ = -1;
        lv_obj_clean(content_);
        label(content_, "Будильник", F20, col::ink, 12, 2);
        int64_t na = app.next_alarm();
        std::string sub = na ? std::string(kWeekdayShort[to_local(na, app.settings.tz).wday]) + " " +
                                   hhmm(to_local(na, app.settings.tz)) + " · " + in_duration(na - app.now)
                             : "Усі вимкнено";
        label_box(content_, sub.c_str(), F12, col::muted, 12, 30, 248);
        if (app.alarms.size() < 6)
            button(content_, "+", 266, 2, 42, 34, col::clawd, col::bg, add_cb, this, F20);
        lv_obj_t *list = panel(content_, 0, 50, W, 136);
        lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(list, LV_OBJ_FLAG_CLICKABLE);  // scrolling starts only on a clickable object
        lv_obj_set_scroll_dir(list, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(list, 6, 0);
        lv_obj_set_style_pad_hor(list, 10, 0);
        if (app.alarms.empty()) {
            lv_obj_t *e = panel(list, 0, 0, 300, 120);
            empty_state(e, 20, "Немає будильників", "Натисни «+», щоб Clawd тебе розбудив.");
        }
        for (auto &a : app.alarms) {
            lv_obj_t *row = box(list, 0, 0, 300, 50, col::card, 14);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(row, (void *)(intptr_t)a.id);
            lv_obj_add_event_cb(row, edit_cb, LV_EVENT_CLICKED, this);
            label(row, hhmm(a.hour, a.min).c_str(), F30, a.enabled ? col::ink : col::card2, 12, 6);
            std::string d = alarm_days_text(a.days);
            if (!a.label.empty() && a.label != d && lower_first(a.label) != d) d = a.label + " · " + d;
            user_text(label_box(row, d.c_str(), F12, a.enabled ? col::muted : col::card2, 104, 17, 120));
            lv_obj_t *sw = lv_switch_create(row);
            lv_obj_set_pos(sw, 238, 12);
            lv_obj_set_size(sw, 50, 26);
            style_switch(sw);
            if (a.enabled) lv_obj_add_state(sw, LV_STATE_CHECKED);
            lv_obj_set_user_data(sw, (void *)(intptr_t)a.id);
            lv_obj_add_event_cb(sw, toggle_cb, LV_EVENT_VALUE_CHANGED, this);
            lv_obj_set_ext_click_area(sw, 8);
        }
    }

    static void style_switch(lv_obj_t *sw) {
        lv_obj_set_style_bg_color(sw, c(col::card2), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(sw, c(col::accent), LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(sw, c(col::ink), LV_PART_KNOB);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_KNOB);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_KNOB);
        lv_obj_set_style_pad_all(sw, -3, LV_PART_KNOB);
    }

    static lv_obj_t *drum(lv_obj_t *p, int x, int count, int sel) {
        static std::string opts[2];
        std::string &o = opts[count == 24 ? 0 : 1];
        o.clear();
        for (int i = 0; i < count; i++) {
            char b[4];
            snprintf(b, sizeof b, "%02d", i);
            if (i) o += "\n";
            o += b;
        }
        lv_obj_t *r = lv_roller_create(p);
        lv_roller_set_options(r, o.c_str(), LV_ROLLER_MODE_INFINITE);
        lv_roller_set_visible_row_count(r, 3);
        lv_obj_set_pos(r, x, 34);
        lv_obj_set_width(r, 74);
        lv_obj_set_style_text_font(r, F30, 0);
        lv_obj_set_style_text_color(r, c(col::muted), 0);
        lv_obj_set_style_bg_color(r, c(col::card), 0);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(r, 0, 0);
        lv_obj_set_style_radius(r, 14, 0);
        lv_obj_set_style_text_align(r, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_bg_color(r, c(col::clawd), LV_PART_SELECTED);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_PART_SELECTED);
        lv_obj_set_style_text_color(r, c(col::bg), LV_PART_SELECTED);
        lv_obj_set_style_radius(r, 10, LV_PART_SELECTED);
        lv_obj_set_style_anim_duration(r, 200, 0);
        lv_roller_set_selected(r, sel, LV_ANIM_OFF);
        return r;
    }

    void show_editor(int id) {
        editing_ = id;
        lv_obj_clean(content_);
        Alarm a;
        for (auto &x : app.alarms)
            if (x.id == id) a = x;
        if (id == 0) {
            a.hour = 7;
            a.min = 30;
            a.days = 0x1F;
        }
        days_ = a.days;
        label(content_, id ? "Змінити будильник" : "Новий будильник", F16, col::ink, 12, 4);
        hr_ = drum(content_, 14, 24, a.hour);
        label(content_, ":", F30, col::muted, 92, 72);
        mn_ = drum(content_, 104, 60, a.min);
        // weekdays 2 rows of toggles
        for (int i = 0; i < 7; i++) {
            lv_obj_t *b = button(content_, kWeekdayShort[i], 190 + (i % 4) * 30, 34 + (i / 4) * 34, 28, 30,
                                 (days_ >> i) & 1u ? col::accent : col::card, (days_ >> i) & 1u ? col::bg : col::muted,
                                 day_cb, this, F12);
            lv_obj_set_user_data(b, (void *)(intptr_t)i);
            day_btn_[i] = b;
        }
        button(content_, "Зберегти", 190, 108, 118, 30, col::clawd, col::bg, save_cb, this, F14);
        if (id) button(content_, "Видалити", 190, 144, 56, 28, col::card, col::red, del_cb, this, F12);
        button(content_, "Назад", id ? 252 : 190, 144, id ? 56 : 118, 28, col::card, col::ink, back_cb, this, F12);
    }

    static AlarmScreen *self(lv_event_t *e) { return static_cast<AlarmScreen *>(lv_event_get_user_data(e)); }
    static void add_cb(lv_event_t *e) {
        auto *s = self(e);
        s->later([s]() { s->show_editor(0); });
    }
    static void edit_cb(lv_event_t *e) {
        auto *s = self(e);
        int id = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s, id]() { s->show_editor(id); });
    }
    static void toggle_cb(lv_event_t *e) {
        auto *s = self(e);
        lv_obj_t *sw = (lv_obj_t *)lv_event_get_target(e);
        int id = (int)(intptr_t)lv_obj_get_user_data(sw);
        for (auto a : s->app.alarms)
            if (a.id == id) {
                a.enabled = lv_obj_has_state(sw, LV_STATE_CHECKED);
                s->app.alarm_update(a);
            }
    }
    static void day_cb(lv_event_t *e) {
        auto *s = self(e);
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->days_ ^= 1u << i;
        bool on = (s->days_ >> i) & 1u;
        lv_obj_set_style_bg_color(s->day_btn_[i], c(on ? col::accent : col::card), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(s->day_btn_[i], 0), c(on ? col::bg : col::muted), 0);
    }
    static void save_cb(lv_event_t *e) {
        auto *s = self(e);
        uint8_t h = lv_roller_get_selected(s->hr_), m = lv_roller_get_selected(s->mn_);
        if (s->editing_ == 0) {
            s->app.alarm_add(h, m, s->days_);
        } else {
            for (auto a : s->app.alarms)
                if (a.id == s->editing_) {
                    a.hour = h;
                    a.min = m;
                    a.days = s->days_;
                    a.enabled = true;
                    s->app.alarm_update(a);
                }
        }
        s->key_.clear();
        s->later([s]() { s->show_list(); });
    }
    static void del_cb(lv_event_t *e) {
        auto *s = self(e);
        s->app.alarm_remove(s->editing_);
        s->key_.clear();
        s->later([s]() { s->show_list(); });
    }
    static void back_cb(lv_event_t *e) {
        auto *s = self(e);
        s->key_.clear();
        s->later([s]() { s->show_list(); });
    }

private:
    lv_obj_t *content_ = nullptr, *hr_ = nullptr, *mn_ = nullptr;
    lv_obj_t *day_btn_[7] = {};
    uint8_t days_ = 0x1F;
    int editing_ = -1;
    std::string key_;
};

}  // namespace

std::unique_ptr<Screen> make_clock(App &a) { return std::unique_ptr<Screen>(new ClockScreen(a)); }
std::unique_ptr<Screen> make_focus(App &a) { return std::unique_ptr<Screen>(new FocusScreen(a)); }
std::unique_ptr<Screen> make_calendar(App &a) { return std::unique_ptr<Screen>(new CalendarScreen(a)); }
std::unique_ptr<Screen> make_alarm(App &a) { return std::unique_ptr<Screen>(new AlarmScreen(a)); }

}  // namespace ui
