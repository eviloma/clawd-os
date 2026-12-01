// Clock & weather (D-11), Pomodoro (D-12), Calendar (D-18).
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

}  // namespace

std::unique_ptr<Screen> make_clock(App &a) { return std::unique_ptr<Screen>(new ClockScreen(a)); }
std::unique_ptr<Screen> make_focus(App &a) { return std::unique_ptr<Screen>(new FocusScreen(a)); }
std::unique_ptr<Screen> make_calendar(App &a) { return std::unique_ptr<Screen>(new CalendarScreen(a)); }

}  // namespace ui
