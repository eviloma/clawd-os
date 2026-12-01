#include "shell.h"
#include <stdio.h>
#include "clawd.h"
#include "core/fmt.h"
#include "theme.h"

namespace ui {

using namespace clawd;

enum OverlayKind { OV_NONE = 0, OV_PERM, OV_ALARM, OV_REMINDER, OV_SALUTE, OV_PAIR, OV_UPDATE };

// Overlay state that must outlive a single callback.
struct Overlays {
    static Shell *shell;
    static std::unique_ptr<ClawdView> clawd;
    static lv_obj_t *hold_arc;
    static uint32_t hold_start;
    static bool holding;

    static void perm_cb(lv_event_t *e) {
        const char *decision = static_cast<const char *>(lv_event_get_user_data(e));
        App &a = shell->app;
        if (!a.perms.empty()) a.perm_answer(a.perms.front().id, decision);
    }
    static void alarm_snooze_cb(lv_event_t *) { shell->app.alarm_snooze(); }
    static void alarm_hold_cb(lv_event_t *e) {
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_PRESSED) {
            holding = true;
            hold_start = lv_tick_get();
        } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
            holding = false;
            if (hold_arc) lv_arc_set_value(hold_arc, 0);
        }
    }
    static void reminder_ok_cb(lv_event_t *) { shell->app.reminder_ok(); }
    static void reminder_snooze_cb(lv_event_t *) { shell->app.reminder_snooze(); }
    static void salute_close_cb(lv_event_t *) {
        shell->app.salute_until = 0;
        shell->app.touch();
    }
    static void pair_close_cb(lv_event_t *) { shell->app.close_pairing(); }
    static void update_yes_cb(lv_event_t *) { shell->app.accept_update(); }
    static void update_no_cb(lv_event_t *) { shell->app.decline_update(); }
    static void night_tap_cb(lv_event_t *) { shell->user_activity(); }
    static void list_cb(lv_event_t *) {
        defer([]() { shell->open_list(); });
    }
    static void close_cb(lv_event_t *) {
        defer([]() { shell->back_to_carousel(); });
    }
};
Shell *Overlays::shell = nullptr;
std::unique_ptr<ClawdView> Overlays::clawd;
lv_obj_t *Overlays::hold_arc = nullptr;
uint32_t Overlays::hold_start = 0;
bool Overlays::holding = false;

Shell::Shell(App &a) : app(a) { Overlays::shell = this; }

void Shell::begin() {
    init_theme();
    scr_ = lv_screen_active();
    lv_obj_set_style_bg_color(scr_, c(col::bg), 0);
    lv_obj_set_style_bg_opa(scr_, LV_OPA_COVER, 0);
    no_scroll(scr_);
    stage_ = panel(scr_, 0, 0, W, H);
    lv_obj_add_event_cb(scr_, gesture_cb, LV_EVENT_GESTURE, this);
    build_chrome();
    if (!app.settings.first_run_done) {
        mode_ = Mode::FirstRun;
        show(make_first_run(app), 0);
    } else {
        mode_ = Mode::Carousel;
        car_idx_ = 0;
        cur_id_ = app.settings.carousel.empty() ? ScreenId::Home : app.settings.carousel[0];
        show(make_screen(cur_id_, app), 0);
    }
    update_chrome();
}

void Shell::restart() {
    finish_anim();
    Overlays::clawd.reset();
    Overlays::hold_arc = nullptr;
    cur_.reset();
    old_.reset();
    lv_obj_clean(lv_layer_top());
    lv_obj_remove_event_cb(scr_, gesture_cb);
    lv_obj_clean(scr_);
    ov_ = night_ = toast_ = boot_ = nullptr;
    boot_done_ = true;
    ov_kind_ = 0;
    ov_key_.clear();
    begin();
}

// ================================================================ navigation

void Shell::show(std::unique_ptr<Screen> s, int dir) {
    if (animating_) finish_anim();
    // Without a slide the old screen goes first: two big screens at once can
    // exhaust LVGL memory (found by the stress pass: 30 to-dos + the app list).
    if (dir == 0 && cur_) {
        lv_obj_t *r = cur_->root;
        cur_.reset();
        lv_obj_delete(r);
    }
    s->shell = this;
    lv_obj_t *root = panel(stage_, dir * W, 0, W, H);
    lv_obj_set_style_bg_color(root, c(col::bg), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);  // so gestures start on empty areas
    lv_obj_add_flag(root, LV_OBJ_FLAG_GESTURE_BUBBLE);
    s->root = root;
    s->build(root);
    s->update();
    old_ = std::move(cur_);
    cur_ = std::move(s);
    subscribe_for(cur_.get());
    if (!old_) {
        update_chrome();
        return;
    }
    if (dir == 0) {
        lv_obj_t *r = old_->root;
        old_.reset();
        lv_obj_delete(r);
        update_chrome();
        return;
    }
    animating_ = true;
    auto slide = [](lv_obj_t *o, int from, int to, Shell *self, bool last) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, o);
        lv_anim_set_exec_cb(&a, [](void *obj, int32_t v) { lv_obj_set_x((lv_obj_t *)obj, v); });
        lv_anim_set_values(&a, from, to);
        lv_anim_set_duration(&a, 220);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        if (last) {
            lv_anim_set_user_data(&a, self);
            lv_anim_set_completed_cb(&a, [](lv_anim_t *an) {
                static_cast<Shell *>(lv_anim_get_user_data(an))->finish_anim();
            });
        }
        lv_anim_start(&a);
    };
    slide(old_->root, 0, -dir * W, this, false);
    slide(root, dir * W, 0, this, true);
    update_chrome();
}

void Shell::finish_anim() {
    if (!animating_) return;
    animating_ = false;
    if (old_) {
        lv_obj_t *r = old_->root;
        lv_anim_delete(r, nullptr);
        old_.reset();
        lv_obj_delete(r);
    }
    if (cur_) {
        lv_anim_delete(cur_->root, nullptr);
        lv_obj_set_x(cur_->root, 0);
    }
}

void Shell::subscribe_for(Screen *s) {
    bool pc = s && s->wants_pc(), media = s && s->wants_media();
    if (pc != subscribed_pc_ || media != subscribed_media_) {
        subscribed_pc_ = pc;
        subscribed_media_ = media;
        app.subscribe(pc, media);
    }
}

void Shell::go(ScreenId id) {
    auto &car = app.settings.carousel;
    for (size_t i = 0; i < car.size(); i++)
        if (car[i] == id) {
            bool was_car = mode_ == Mode::Carousel;
            int dir = (int)i >= car_idx_ ? 1 : -1;
            if (was_car && (int)i == car_idx_) return;
            mode_ = Mode::Carousel;
            car_idx_ = (int)i;
            cur_id_ = id;
            show(make_screen(id, app), was_car ? dir : 0);
            return;
        }
    open_app(id);
}

void Shell::open_app(ScreenId id) {
    mode_ = Mode::App;
    cur_id_ = id;
    show(make_screen(id, app), 0);
}

void Shell::open_list() {
    mode_ = Mode::List;
    show(make_app_list(app), 0);
}

void Shell::back_to_carousel() {
    mode_ = Mode::Carousel;
    auto &car = app.settings.carousel;
    if (car.empty()) car.push_back(ScreenId::Home);
    if (car_idx_ >= (int)car.size()) car_idx_ = 0;
    cur_id_ = car[car_idx_];
    show(make_screen(cur_id_, app), 0);
}

void Shell::rebuild() {
    if (mode_ == Mode::Carousel) back_to_carousel();
    update_chrome();
}

void Shell::swipe(int dir) {
    if (mode_ == Mode::FirstRun) return;
    if (cur_ && !cur_->swipe_ok()) return;
    if (mode_ != Mode::Carousel) {
        if (dir < 0) back_to_carousel();  // swipe right = back
        return;
    }
    auto &car = app.settings.carousel;
    if (car.size() < 2) return;
    car_idx_ = (car_idx_ + dir + (int)car.size()) % (int)car.size();
    cur_id_ = car[car_idx_];
    show(make_screen(cur_id_, app), dir);
}

void Shell::gesture_cb(lv_event_t *e) {
    Shell *self = static_cast<Shell *>(lv_event_get_user_data(e));
    lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
    if (self->night_ || self->ov_) return;
    if (d == LV_DIR_LEFT) self->swipe(+1);
    else if (d == LV_DIR_RIGHT) self->swipe(-1);
    lv_indev_wait_release(lv_indev_active());
}

void Shell::user_activity() {
    last_touch_ms_ = lv_tick_get();
    if (night_) {
        lv_obj_delete(night_);
        night_ = nullptr;
    }
}

void Shell::toast(const std::string &s) { app.toasts.push_back(s); }

// ================================================================ chrome

void Shell::build_chrome() {
    sb_ = panel(scr_, 0, 0, W, SB_H);
    sb_time_ = label(sb_, "--:--", F12, col::muted, 10, 3);
    sb_right_ = panel(sb_, 120, 0, 190, SB_H);
    lv_obj_set_flex_flow(sb_right_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sb_right_, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sb_right_, 6, 0);

    dots_ = panel(scr_, 0, H - 19, W, 7);
    lv_obj_set_flex_flow(dots_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dots_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(dots_, 6, 0);

    list_btn_ = button(scr_, "", W - 36, H - 35, 28, 28, col::card, col::ink, Overlays::list_cb);
    lv_obj_set_style_radius(list_btn_, 10, 0);
    lv_obj_set_ext_click_area(list_btn_, 8);
    for (int i = 0; i < 4; i++) box(list_btn_, 7 + (i % 2) * 9, 7 + (i / 2) * 9, 6, 6, col::clawd, 2);

    close_btn_ = button(scr_, LV_SYMBOL_CLOSE, W - 36, H - 35, 28, 28, col::card, col::muted, Overlays::close_cb,
                        nullptr, &lv_font_montserrat_14);
    lv_obj_set_style_radius(close_btn_, 10, 0);
    lv_obj_set_ext_click_area(close_btn_, 8);
}

static lv_obj_t *sb_item(lv_obj_t *p, const char *t, uint32_t color) {
    lv_obj_t *l = label(p, t, F12, color);
    return l;
}

void Shell::update_chrome() {
    bool fr = mode_ == Mode::FirstRun;
    bool sb = !fr && cur_ && cur_->status_bar();
    if (sb) lv_obj_remove_flag(sb_, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(sb_, LV_OBJ_FLAG_HIDDEN);
    uint32_t sc = cur_ ? cur_->status_color() : col::muted;

    // time
    std::string t = app.sys.time_valid ? hhmm(app.local) : "--:--";
    set_text(sb_time_, t);
    lv_obj_set_style_text_color(sb_time_, c(sc), 0);

    // right side: quiet indicators (D-34)
    char key[96];
    bool paired = !app.settings.pair_token.empty();
    snprintf(key, sizeof key, "%d|%d|%d|%d|%d|%d|%d|%.0f|%d|%06x", (int)app.perms.size(), app.unread_events,
             paired && !app.sys.bridge, app.sys.wifi, app.sys.ap_mode, (int)cur_id_, app.limits.five_hour.valid,
             app.limits.five_hour.pct, app.sys.sd, (unsigned)sc);
    const char *prev = (const char *)lv_obj_get_user_data(sb_right_);
    static std::string last_key;
    if (!prev || last_key != key) {
        last_key = key;
        lv_obj_set_user_data(sb_right_, (void *)last_key.c_str());
        lv_obj_clean(sb_right_);
        if (!app.perms.empty()) {
            char b[16];
            snprintf(b, sizeof b, LV_SYMBOL_WARNING " %d", (int)app.perms.size());
            sb_item(sb_right_, b, col::yellow);
        }
        if (app.unread_events > 0 && cur_id_ != ScreenId::Notify) {
            char b[16];
            snprintf(b, sizeof b, LV_SYMBOL_BELL " %d", app.unread_events);
            sb_item(sb_right_, b, col::accent);
        }
        if (paired && !app.sys.bridge) sb_item(sb_right_, LV_SYMBOL_USB "!", col::red);
        if (app.limits.five_hour.valid && cur_id_ != ScreenId::Limits) {
            char b[16];
            snprintf(b, sizeof b, "5H %.0f%%", app.limits.five_hour.pct);
            Level lv = limit_level(app.limits.five_hour.pct);
            sb_item(sb_right_, b, lv == Level::Danger ? col::red : lv == Level::Warn ? col::yellow : sc);
        }
        if (app.sys.ap_mode) sb_item(sb_right_, "AP", col::yellow);
        else sb_item(sb_right_, LV_SYMBOL_WIFI, app.sys.wifi ? sc : col::red);
    }

    // dots / buttons
    bool car = mode_ == Mode::Carousel;
    if (cur_ && !cur_->chrome()) {
        lv_obj_add_flag(dots_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(list_btn_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(close_btn_, LV_OBJ_FLAG_HIDDEN);
    } else if (car) {
        lv_obj_remove_flag(dots_, LV_OBJ_FLAG_HIDDEN);
        auto &cs = app.settings.carousel;
        if ((int)lv_obj_get_child_count(dots_) != (int)cs.size()) {
            lv_obj_clean(dots_);
            for (size_t i = 0; i < cs.size(); i++) box(dots_, 0, 0, 7, 7, col::card2, 4);
        }
        for (uint32_t i = 0; i < lv_obj_get_child_count(dots_); i++) {
            lv_obj_t *d = lv_obj_get_child(dots_, i);
            bool on = (int)i == car_idx_;
            lv_obj_set_width(d, on ? 18 : 7);
            lv_obj_set_style_bg_color(d, c(on ? col::clawd : col::card2), 0);
        }
        lv_obj_remove_flag(list_btn_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(close_btn_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(dots_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(list_btn_, LV_OBJ_FLAG_HIDDEN);
        if (fr) lv_obj_add_flag(close_btn_, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(close_btn_, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_move_foreground(sb_);
    lv_obj_move_foreground(dots_);
    lv_obj_move_foreground(list_btn_);
    lv_obj_move_foreground(close_btn_);
}

// ================================================================ overlays

static lv_obj_t *dim_layer() {
    lv_obj_t *o = box(lv_layer_top(), 0, 0, W, H, col::crust, 0, LV_OPA_80);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);  // swallow taps below
    return o;
}

static void build_perm(lv_obj_t *ov, App &a) {
    const PermRequest &p = a.perms.front();
    lv_obj_set_style_bg_color(ov, c(col::bg), 0);
    lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, 0);
    box(ov, 0, 176, W, 64, col::floor);
    // sign held by Clawd (D-10)
    lv_obj_t *sign = box(ov, 98, 12, 214, 108, col::paper, 10);
    std::string head = (p.project.empty() ? std::string("Claude") : p.project) + " хоче запустити:";
    label_box(sign, utf8_ellipsize(head, 30).c_str(), F12, col::brown, 10, 8, 194);
    std::string cmd = p.tool.empty() ? p.summary : (p.tool + ": " + p.summary);
    lv_obj_t *cl = label_box(sign, utf8_ellipsize(cmd, 90).c_str(), F14, 0x4c3a2c, 10, 28, 194,
                             LV_TEXT_ALIGN_LEFT, true);
    lv_obj_set_height(cl, 72);
    // sign poles
    box(ov, 128, 118, 6, 20, col::wood, 2);
    box(ov, 276, 118, 6, 20, col::wood, 2);
    Overlays::clawd.reset(new ClawdView(ov, 4, 70, 75));
    Overlays::clawd->set_emotion(Emotion::Surprised);
    Overlays::clawd->set_pose(Pose::Wave);
    bubble(ov, "Можна?", 14, 30, 80, col::yellow, col::bg, 30);
    if (a.perms.size() > 1) {
        char b[32];
        snprintf(b, sizeof b, "+ ще %d %s", (int)a.perms.size() - 1,
                 plural((long)a.perms.size() - 1, "запит", "запити", "запитів"));
        label_box(ov, b, F12, col::yellow, 98, 172, 214, LV_TEXT_ALIGN_RIGHT);
    }
    int y = 192, w = 92, gap = 10, x0 = (W - 3 * w - 2 * gap) / 2;
    button(ov, "Так", x0, y, w, 40, col::accent, col::bg, Overlays::perm_cb, (void *)"allow", F16);
    lv_obj_t *al = button(ov, "Завжди", x0 + w + gap, y, w, 40, col::card2, col::ink, Overlays::perm_cb,
                          (void *)"always", F16);
    if (!p.can_always) lv_obj_add_state(al, LV_STATE_DISABLED), lv_obj_set_style_opa(al, LV_OPA_40, 0);
    button(ov, "Ні", x0 + 2 * (w + gap), y, w, 40, col::card2, col::red, Overlays::perm_cb, (void *)"deny", F16);
}

static void build_alarm(lv_obj_t *ov, App &a) {
    lv_obj_set_style_bg_color(ov, c(col::bg), 0);
    lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, 0);
    box(ov, 0, 180, W, 60, col::floor);
    label_box(ov, hhmm(a.local).c_str(), F54, col::ink, 150, 18, 160, LV_TEXT_ALIGN_CENTER);
    const char *lbl = "Підйом!";
    for (auto &al : a.alarms)
        if (al.id == a.ringing_alarm && !al.label.empty()) lbl = al.label.c_str();
    user_text(label_box(ov, lbl, F16, col::yellow, 150, 82, 160, LV_TEXT_ALIGN_CENTER));
    Overlays::clawd.reset(new ClawdView(ov, 18, 60, 85));
    Overlays::clawd->set_emotion(Emotion::Happy);
    Overlays::clawd->set_pose(Pose::Jump);
    // bell in the raised paw
    circle(ov, 120, 56, 10, col::yellow);
    box(ov, 110, 56, 20, 8, col::yellow, 2);
    circle(ov, 120, 68, 3, col::peach);
    // jump animation
    lv_anim_t an;
    lv_anim_init(&an);
    lv_anim_set_var(&an, Overlays::clawd->root());
    lv_anim_set_exec_cb(&an, [](void *o, int32_t v) { lv_obj_set_style_translate_y((lv_obj_t *)o, v, 0); });
    lv_anim_set_values(&an, 0, -14);
    lv_anim_set_duration(&an, 260);
    lv_anim_set_playback_duration(&an, 260);
    lv_anim_set_repeat_count(&an, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&an);
    // hold-to-stop ring (D-29)
    lv_obj_t *arc = lv_arc_create(ov);
    lv_obj_set_pos(arc, 176, 118);
    lv_obj_set_size(arc, 64, 64);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_rotation(arc, 270);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, c(col::card2), LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, c(col::clawd), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    Overlays::hold_arc = arc;
    lv_obj_t *stop = box(ov, 184, 126, 48, 48, col::clawd, LV_RADIUS_CIRCLE);
    label(stop, LV_SYMBOL_STOP, &lv_font_montserrat_20, col::bg);
    lv_obj_center(lv_obj_get_child(stop, 0));
    lv_obj_add_flag(stop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(stop, 12);
    lv_obj_add_event_cb(stop, Overlays::alarm_hold_cb, LV_EVENT_ALL, nullptr);
    label_box(ov, "Утримуй 3 с", F12, col::muted, 150, 186, 116, LV_TEXT_ALIGN_CENTER);
    button(ov, "Ще 10 хв", 252, 134, 60, 34, col::card, col::ink, Overlays::alarm_snooze_cb, nullptr, F12);
}

static void build_reminder(lv_obj_t *ov, App &a) {
    const CalEvent *e = a.reminder();
    lv_obj_t *card = box(ov, 16, 34, 288, 172, col::bg, 16);
    lv_obj_set_style_border_width(card, 3, 0);
    lv_obj_set_style_border_color(card, c(col::yellow), 0);
    label(card, "Пора!", F20, col::yellow, 16, 12);
    lv_obj_t *tl = label_box(card, e->title.c_str(), F16, col::ink, 16, 44, 180, LV_TEXT_ALIGN_LEFT, true);
    lv_obj_set_height(tl, 2 * lv_font_get_line_height(F16));  // two lines at most, then "…"
    lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
    DateTime st = to_local(e->start, a.settings.tz);
    std::string when = hhmm(st) + " · " + in_duration(e->start - a.now);
    if (!e->location.empty()) when += " · " + utf8_ellipsize(e->location, 16);
    label_box(card, when.c_str(), F12, col::muted, 16, 92, 260);
    Overlays::clawd.reset(new ClawdView(card, 196, 10, 60));
    Overlays::clawd->set_emotion(Emotion::Surprised);
    Overlays::clawd->set_pose(Pose::Wave);
    button(card, "Ок", 16, 118, 120, 40, col::accent, col::bg, Overlays::reminder_ok_cb, nullptr, F16);
    button(card, "Ще 5 хв", 148, 118, 120, 40, col::card, col::ink, Overlays::reminder_snooze_cb, nullptr, F16);
}

static void build_salute(lv_obj_t *ov, App &a) {
    lv_obj_set_style_bg_color(ov, c(col::crust), 0);
    lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, 0);
    static const uint32_t cs[] = {col::red, col::yellow, col::green, col::blue, col::pink, col::peach, col::accent};
    static const int pos[][2] = {{60, 50}, {250, 40}, {160, 30}, {90, 120}, {240, 120}, {40, 180}, {280, 190}};
    for (int i = 0; i < 7; i++) {
        lv_obj_t *f = circle(ov, pos[i][0], pos[i][1], 4, cs[i]);
        lv_obj_set_style_border_width(f, 3, 0);
        lv_obj_set_style_border_color(f, c(cs[i]), 0);
        lv_obj_set_style_bg_opa(f, LV_OPA_TRANSP, 0);
        lv_anim_t an;
        lv_anim_init(&an);
        lv_anim_set_var(&an, f);
        lv_anim_set_exec_cb(&an, [](void *o, int32_t v) {
            lv_obj_t *ob = (lv_obj_t *)o;
            int cx = lv_obj_get_x(ob) + lv_obj_get_width(ob) / 2, cy = lv_obj_get_y(ob) + lv_obj_get_height(ob) / 2;
            lv_obj_set_size(ob, v * 2, v * 2);
            lv_obj_set_pos(ob, cx - v, cy - v);
            lv_obj_set_style_opa(ob, (lv_opa_t)(255 - v * 255 / 40), 0);
        });
        lv_anim_set_values(&an, 4, 38);
        lv_anim_set_duration(&an, 1100);
        lv_anim_set_delay(&an, i * 230);
        lv_anim_set_repeat_count(&an, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_repeat_delay(&an, 400);
        lv_anim_start(&an);
    }
    char b[48];
    snprintf(b, sizeof b, "З Новим %d!", a.local.year);
    lv_obj_t *t = label_box(ov, b, F20, col::yellow, 0, 70, W, LV_TEXT_ALIGN_CENTER);
    (void)t;
    Overlays::clawd.reset(new ClawdView(ov, 110, 110, 80));
    Overlays::clawd->set_emotion(Emotion::Happy);
    Overlays::clawd->set_pose(Pose::HoldUp);
    Overlays::clawd->set_outfit(0);
    label_box(ov, "торкнись, щоб закрити", F12, col::muted, 0, 222, W, LV_TEXT_ALIGN_CENTER);
    lv_obj_add_event_cb(ov, Overlays::salute_close_cb, LV_EVENT_CLICKED, nullptr);
}

static void build_pair(lv_obj_t *ov, App &a) {
    lv_obj_t *card = box(ov, 20, 30, 280, 180, col::bg, 16);
    label_box(card, "Під'єднання ПК", F16, col::ink, 0, 14, 280, LV_TEXT_ALIGN_CENTER);
    label_box(card, "Введи цей код у clawd-bridge:", F12, col::muted, 0, 40, 280, LV_TEXT_ALIGN_CENTER);
    std::string code = a.sys.pair_code.substr(0, 3) + " " + a.sys.pair_code.substr(3);
    label_box(card, code.c_str(), F54, col::clawd, 0, 62, 280, LV_TEXT_ALIGN_CENTER);
    char b[48];
    snprintf(b, sizeof b, "діє ще %d с", (int)(a.sys.pair_until - a.now));
    label_box(card, b, F12, col::muted, 0, 128, 280, LV_TEXT_ALIGN_CENTER);
    button(card, "Скасувати", 90, 146, 100, 28, col::card, col::ink, Overlays::pair_close_cb, nullptr, F12);
}

static void build_update(lv_obj_t *ov, App &a) {
    lv_obj_t *card = box(ov, 20, 40, 280, 160, col::bg, 16);
    label(card, "Є оновлення!", F20, col::accent, 16, 12);
    std::string v = "Версія " + a.sys.update_fw + " (зараз " + a.sys.fw + ")";
    label_box(card, v.c_str(), F12, col::muted, 16, 42, 250);
    lv_obj_t *notes = label_box(card, a.sys.update_notes.c_str(), F12, col::ink, 16, 62, 170, LV_TEXT_ALIGN_LEFT, true);
    lv_obj_set_height(notes, 3 * lv_font_get_line_height(F12));  // three lines, then "…" (buttons below)
    lv_label_set_long_mode(notes, LV_LABEL_LONG_DOT);
    Overlays::clawd.reset(new ClawdView(card, 196, 36, 60));
    Overlays::clawd->set_emotion(Emotion::Happy);
    button(card, "Оновити", 16, 110, 120, 36, col::accent, col::bg, Overlays::update_yes_cb, nullptr, F14);
    button(card, "Пізніше", 146, 110, 118, 36, col::card, col::ink, Overlays::update_no_cb, nullptr, F14);
}

void Shell::update_overlay() {
    int kind = OV_NONE;
    std::string key;
    if (!app.perms.empty()) {
        kind = OV_PERM;
        key = app.perms.front().id + "#" + std::to_string(app.perms.size());
    } else if (app.ringing_alarm >= 0) {
        kind = OV_ALARM;
        key = std::to_string(app.ringing_alarm) + "#" + std::to_string(app.local.min);
    } else if (const CalEvent *e = app.reminder()) {
        kind = OV_REMINDER;
        key = e->uid + "#" + std::to_string((e->start - app.now) / 60);
    } else if (app.salute_until > app.now) {
        kind = OV_SALUTE;
        key = "ny";
    } else if (!app.sys.pair_code.empty()) {
        kind = OV_PAIR;
        key = app.sys.pair_code + std::to_string(app.sys.pair_until - app.now);
    } else if (app.sys.update_offer) {
        kind = OV_UPDATE;
        key = app.sys.update_fw;
    }
    if (kind == ov_kind_ && key == ov_key_) return;
    bool same_kind = kind == ov_kind_ && ov_;
    if (ov_) {
        Overlays::clawd.reset();
        Overlays::hold_arc = nullptr;
        lv_obj_delete(ov_);
        ov_ = nullptr;
    }
    ov_kind_ = kind;
    ov_key_ = key;
    if (kind == OV_NONE) return;
    if (night_) {
        lv_obj_delete(night_);
        night_ = nullptr;
    }
    ov_ = dim_layer();
    switch (kind) {
        case OV_PERM: build_perm(ov_, app); break;
        case OV_ALARM: build_alarm(ov_, app); break;
        case OV_REMINDER: build_reminder(ov_, app); break;
        case OV_SALUTE: build_salute(ov_, app); break;
        case OV_PAIR: build_pair(ov_, app); break;
        case OV_UPDATE: build_update(ov_, app); break;
    }
    if (!same_kind) fade_in(ov_, 150);
}

// ================================================================ night mode (design-spec rule 5)

void Shell::update_night(uint32_t now_ms) {
    bool want = app.sys.night && !ov_ && mode_ != Mode::FirstRun && now_ms - last_touch_ms_ > 30000 &&
                (!cur_ || cur_->swipe_ok());
    if (want && !night_) {
        night_ = box(lv_layer_top(), 0, 0, W, H, col::crust);
        lv_obj_add_flag(night_, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(night_, Overlays::night_tap_cb, LV_EVENT_PRESSED, nullptr);
        label_box(night_, "", F54, col::card2, 0, 50, W, LV_TEXT_ALIGN_CENTER);
        label_box(night_, "", F12, col::card2, 0, 112, W, LV_TEXT_ALIGN_CENTER);
        // tiny sleeping Clawd
        lv_obj_t *z = panel(night_, 130, 150, 90, 70);
        lv_obj_add_flag(z, LV_OBJ_FLAG_OVERFLOW_VISIBLE);  // "z Z" sticks out of Clawd
        ClawdView *cv = new ClawdView(z, 0, 0, 50);
        cv->set_emotion(Emotion::Sleep);
        cv->set_pose(Pose::Sit);
        lv_obj_set_style_opa(cv->root(), LV_OPA_50, 0);
        // the view's timers are harmless for Sleep; free it with the night layer
        lv_obj_add_event_cb(z, [](lv_event_t *e) { delete static_cast<ClawdView *>(lv_event_get_user_data(e)); },
                            LV_EVENT_DELETE, cv);
    } else if (!want && night_ && app.sys.night == false) {
        lv_obj_delete(night_);
        night_ = nullptr;
    }
    if (night_) {
        set_text(lv_obj_get_child(night_, 0), app.sys.time_valid ? hhmm(app.local) : "");
        int id = -1;
        int64_t na = app.next_alarm(&id);
        std::string sub;
        if (na) sub = std::string(LV_SYMBOL_BELL " ") + hhmm(to_local(na, app.settings.tz));
        set_text(lv_obj_get_child(night_, 1), sub);
    }
}

// ================================================================ boot checklist (D-34)

void Shell::update_boot(uint32_t now_ms) {
    if (boot_done_) return;
    if (!boot_) {
        boot_started_ = now_ms;
        boot_ = box(lv_layer_top(), 0, 0, W, H, col::bg);
        lv_obj_add_flag(boot_, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(boot_, [](lv_event_t *e) { static_cast<Shell *>(lv_event_get_user_data(e))->boot_started_ = 0; },
                            LV_EVENT_CLICKED, this);
        ClawdView *cv = new ClawdView(boot_, 16, 64, 70);
        cv->set_emotion(Emotion::Happy);
        cv->set_pose(Pose::Wave);
        lv_obj_add_event_cb(boot_, [](lv_event_t *e) { delete static_cast<ClawdView *>(lv_event_get_user_data(e)); },
                            LV_EVENT_DELETE, cv);
        label(boot_, "Прокидаюсь…", F20, col::ink, 116, 22);
        lv_obj_t *list = panel(boot_, 116, 58, 196, 170);
        lv_obj_set_user_data(boot_, list);
    }
    struct Item {
        const char *name;
        int state;  // 0 waiting, 1 ok, 2 problem
        std::string note;
    };
    bool paired = !app.settings.pair_token.empty();
    Item items[] = {
        {"Екран і тач", 1, ""},
        {"SD-картка", app.sys.sd ? 1 : 2, app.sys.sd ? "" : "немає"},
        {"Wi-Fi", app.sys.wifi ? 1 : app.sys.ap_mode ? 2 : 0, app.sys.wifi ? "" : app.sys.ap_mode ? "Clawd-setup" : ""},
        {"ПК-міст", app.sys.bridge ? 1 : paired ? 0 : 2, app.sys.bridge ? "" : paired ? "" : "не спарено"},
        {"Час і погода", app.sys.time_valid && app.weather.valid ? 1 : 0, ""},
    };
    lv_obj_t *list = (lv_obj_t *)lv_obj_get_user_data(boot_);
    lv_obj_clean(list);
    bool all = true;
    for (int i = 0; i < 5; i++) {
        const Item &it = items[i];
        all &= it.state != 0;
        uint32_t cc = it.state == 1 ? col::green : it.state == 2 ? col::yellow : col::card2;
        lv_obj_t *dot = box(list, 0, i * 32 + 2, 22, 22, cc, 7);
        lv_obj_center(label(dot, it.state == 1 ? LV_SYMBOL_OK : it.state == 2 ? "!" : "", &lv_font_montserrat_14, col::bg));
        label(list, it.name, F14, it.state ? col::ink : col::muted, 32, i * 32 + 3);
        if (!it.note.empty()) label_box(list, it.note.c_str(), F12, col::muted, 100, i * 32 + 5, 94, LV_TEXT_ALIGN_RIGHT);
    }
    uint32_t elapsed = now_ms - boot_started_;
    bool timeout = boot_started_ == 0 || elapsed > 10000;
    if ((all && elapsed > 1500) || timeout) {
        boot_done_ = true;
        lv_obj_fade_out(boot_, 250, 0);
        lv_obj_delete_delayed(boot_, 300);
        boot_ = nullptr;
    }
}

// ================================================================ loop

void Shell::loop(uint32_t now_ms) {
    if (cur_ && now_ms - last_frame_ms_ >= 33) {
        uint32_t dt = last_frame_ms_ ? now_ms - last_frame_ms_ : 33;
        last_frame_ms_ = now_ms;
        if (!animating_) cur_->frame(dt);
        // alarm hold-to-stop progress
        if (Overlays::holding && Overlays::hold_arc) {
            uint32_t held = now_ms - Overlays::hold_start;
            lv_arc_set_value(Overlays::hold_arc, (int)(held * 100 / 3000));
            if (held >= 3000) {
                Overlays::holding = false;
                app.alarm_stop();
            }
        }
    }
    if (now_ms - last_update_ms_ < 100) return;
    last_update_ms_ = now_ms;
    if (app.rev != seen_rev_ || app.now != seen_sec_) {
        seen_rev_ = app.rev;
        seen_sec_ = app.now;
        if (cur_) cur_->update();
        update_chrome();
        update_overlay();
    }
    // toasts
    if (toast_ && now_ms > toast_until_) {
        lv_obj_delete(toast_);
        toast_ = nullptr;
    }
    if (!toast_ && !app.toasts.empty()) {
        std::string s = app.toasts.front();
        app.toasts.erase(app.toasts.begin());
        toast_ = box(lv_layer_top(), 0, 26, LV_SIZE_CONTENT, LV_SIZE_CONTENT, col::card, 14);
        lv_obj_add_flag(toast_, LV_OBJ_FLAG_USER_2);  // floats over everything for a moment (UI lint skips it)
        lv_obj_set_style_pad_hor(toast_, 14, 0);
        lv_obj_set_style_pad_ver(toast_, 6, 0);
        lv_obj_set_style_border_width(toast_, 2, 0);
        lv_obj_set_style_border_color(toast_, c(col::clawd), 0);
        // long messages wrap to a second line instead of being cut
        lv_obj_t *tl = label(toast_, utf8_ellipsize(s, 80).c_str(), F14, col::ink);
        lv_obj_set_style_max_width(tl, W - 24 - 28 - 4, 0);
        lv_label_set_long_mode(tl, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(tl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(toast_, LV_ALIGN_TOP_MID, 0, 26);
        fade_in(toast_, 150);
        toast_until_ = now_ms + 2200 + 40 * (uint32_t)utf8_length(s);  // longer text stays longer
    }
    update_night(now_ms);
    if (mode_ != Mode::FirstRun) update_boot(now_ms);
    else boot_done_ = true;
}

}  // namespace ui
