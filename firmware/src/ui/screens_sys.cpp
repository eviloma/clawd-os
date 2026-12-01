// Settings on the device (D-14) and the first-run conversation (D-15).
#include <stdio.h>
#include "clawd.h"
#include "core/fmt.h"
#include "hal/hal.h"
#include "room.h"
#include "screens.h"
#include "shell.h"
#include "theme.h"
#include "widgets.h"

namespace ui {

using namespace clawd;

namespace {

lv_obj_t *qr(lv_obj_t *p, int x, int y, int size, const std::string &data) {
    lv_obj_t *frame = box(p, x - 6, y - 6, size + 12, size + 12, col::white, 10);
    lv_obj_t *q = lv_qrcode_create(frame);
    lv_qrcode_set_size(q, size);
    lv_qrcode_set_dark_color(q, c(col::bg));
    lv_qrcode_set_light_color(q, c(col::white));
    lv_qrcode_update(q, data.c_str(), data.size());
    lv_obj_set_pos(q, 6, 6);
    return frame;
}

lv_obj_t *slider(lv_obj_t *p, int x, int y, int w, int v, lv_event_cb_t cb, void *user) {
    lv_obj_t *s = lv_slider_create(p);
    lv_obj_set_pos(s, x, y);
    lv_obj_set_size(s, w, 10);
    lv_slider_set_range(s, 0, 100);
    lv_slider_set_value(s, v, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s, c(col::card2), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s, 5, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s, c(col::accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s, 5, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, c(col::ink), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(s, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_pad_all(s, 6, LV_PART_KNOB);
    lv_obj_set_ext_click_area(s, 12);
    lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, user);
    lv_obj_add_event_cb(s, cb, LV_EVENT_RELEASED, user);
    return s;
}

lv_obj_t *toggle(lv_obj_t *p, int x, int y, bool on, lv_event_cb_t cb, void *user) {
    lv_obj_t *sw = lv_switch_create(p);
    lv_obj_set_pos(sw, x, y);
    lv_obj_set_size(sw, 46, 24);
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
    if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_set_ext_click_area(sw, 8);
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, user);
    return sw;
}

// ================================================================ Settings

class SettingsScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override {
        root = r;
        title(root, "Налаштування");
        Settings &s = app.settings;
        label(root, "Яскравість", F12, col::muted, 14, 52);
        slider(root, 16, 72, 160, s.brightness, bright_cb, this);
        label(root, "Гучність", F12, col::muted, 14, 90);
        slider(root, 16, 110, 160, s.volume, vol_cb, this);
        label(root, "Не турбувати", F14, col::ink, 14, 132);
        toggle(root, 140, 130, s.dnd, dnd_cb, this);
        label(root, "Авто-нічний", F14, col::ink, 14, 162);
        toggle(root, 140, 160, s.auto_night, night_cb, this);
        // QR for the phone page (everything else lives there, D-14)
        qr(root, 206, 36, 92, hal::setup_url());
        label_box(root, "clawd.local", F12, col::ink, 194, 140, 116, LV_TEXT_ALIGN_CENTER);
        info_ = label_box(root, "", F12, col::muted, 194, 156, 116, LV_TEXT_ALIGN_CENTER);
        button(root, "Під'єднати ПК", 10, 192, 112, 30, col::card, col::ink, pair_cb, this, F12);
        button(root, "Тач", 128, 192, 60, 30, col::card, col::ink, cal_cb, this, F12);
        button(root, "Про", 194, 192, 60, 30, col::card, col::ink, about_cb, this, F12);
    }

    void update() override {
        std::string i = app.sys.ap_mode ? "Wi-Fi: Clawd-setup" : app.sys.wifi ? app.sys.ip : "немає Wi-Fi";
        set_text(info_, i);
    }

    static SettingsScreen *self(lv_event_t *e) { return static_cast<SettingsScreen *>(lv_event_get_user_data(e)); }
    static void bright_cb(lv_event_t *e) {
        auto *s = self(e);
        int v = lv_slider_get_value((lv_obj_t *)lv_event_get_target(e));
        s->app.settings.brightness = (uint8_t)(v < 5 ? 5 : v);
        hal::set_backlight(s->app.settings.brightness);
        if (lv_event_get_code(e) == LV_EVENT_RELEASED) s->app.saved_changed();
    }
    static void vol_cb(lv_event_t *e) {
        auto *s = self(e);
        s->app.settings.volume = (uint8_t)lv_slider_get_value((lv_obj_t *)lv_event_get_target(e));
        hal::set_volume(s->app.settings.volume);
        if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
            hal::beep(1320, 60);
            s->app.saved_changed();
        }
    }
    static void dnd_cb(lv_event_t *e) {
        auto *s = self(e);
        s->app.settings.dnd = lv_obj_has_state((lv_obj_t *)lv_event_get_target(e), LV_STATE_CHECKED);
        s->app.saved_changed();
    }
    static void night_cb(lv_event_t *e) {
        auto *s = self(e);
        s->app.settings.auto_night = lv_obj_has_state((lv_obj_t *)lv_event_get_target(e), LV_STATE_CHECKED);
        s->app.saved_changed();
    }
    static void pair_cb(lv_event_t *e) { self(e)->app.open_pairing(); }
    static void cal_cb(lv_event_t *) { hal::start_touch_calibration(); }
    static void about_cb(lv_event_t *e) {
        App &a = self(e)->app;
        char b[96];
        snprintf(b, sizeof b, "Clawd OS %s · SD %s · ПК %s", a.sys.fw.c_str(), a.sys.sd ? "є" : "немає",
                 a.settings.bridge_name.empty() ? "—" : a.settings.bridge_name.c_str());
        a.toasts.push_back(b);
    }

private:
    lv_obj_t *info_ = nullptr;
};

// ================================================================ First run: a conversation with Clawd

class FirstRunScreen : public Screen {
public:
    using Screen::Screen;
    bool status_bar() const override { return false; }
    bool swipe_ok() const override { return false; }

    void build(lv_obj_t *r) override {
        root = r;
        letter_ = hal::read_letter();
        step(0);
    }

    void update() override {
        // Wi-Fi joined while we wait on the AP step → move on by itself
        if (step_ == 3 && app.sys.wifi) step(4);
    }

    void step(int n) {
        step_ = n;
        cv_.reset();
        lv_obj_clean(root);
        box(root, 0, 196, W, 44, col::floor);
        bool small = n == 2 || n == 3 || n == 4;
        cv_.reset(new ClawdView(root, small ? 6 : 14, small ? 120 : 92, small ? 60 : 85));
        cv_->set_emotion(n == 0 ? Emotion::Happy : n == 2 ? Emotion::Surprised : Emotion::Happy);
        cv_->set_pose(n == 0 ? Pose::Wave : Pose::Stand);
        cv_->set_outfit(app.outfit());
        cv_->set_bob(true);
        switch (n) {
            case 0:
                bubble(root, "Привіт! Я Clawd.", 110, 30, 200);
                bubble(root, "Тепер я житиму в тебе на столі і допомагатиму з Claude Code!", 110, 76, 200);
                replies({{"Привіт!", 1}});
                break;
            case 1:
                bubble(root, "У мене для тебе є лист…", 110, 40, 200);
                bubble(root, "Від Таємного Санти!", 110, 86, 200, col::yellow, col::bg);
                replies({{"Відкрити", 2}});
                break;
            case 2: {
                lv_obj_t *paper = box(root, 74, 10, 240, 176, col::paper, 10);
                lv_obj_t *t = label_box(paper, letter_.empty() ? "З Новим роком! Нехай цей маленький краб приносить радість щодня." : letter_.c_str(),
                                        HAND, col::brown, 12, 8, 216, LV_TEXT_ALIGN_LEFT, true);
                lv_obj_set_height(t, 160);
                lv_obj_add_flag(paper, LV_OBJ_FLAG_SCROLLABLE);
                replies({{"Дякую!", 3}, {"Ще раз", 1}});
                break;
            }
            case 3: {
                if (app.sys.wifi) {
                    step(4);
                    return;
                }
                bubble(root, "Під'єднай мене до Wi-Fi: скануй QR телефоном.", 80, 14, 230);
                qr(root, 112, 76, 96, "WIFI:S:" + hal::ap_ssid() + ";T:nopass;;");
                label_box(root, hal::ap_ssid().c_str(), F12, col::muted, 220, 120, 96);
                replies({{"Як це?", 5}, {"Далі", 4}});
                break;
            }
            case 4:
                bubble(root, "Відкрий цю сторінку — там налаштування, справи і фото.", 80, 14, 230);
                qr(root, 112, 76, 96, hal::setup_url());
                label_box(root, "clawd.local", F12, col::muted, 220, 120, 96);
                replies({{"Далі", 6}});
                break;
            case 5:
                bubble(root, "Наведи камеру на QR: телефон під'єднається до «Clawd-setup» і сам відкриє сторінку. Там вибери свою мережу.",
                       100, 20, 214);
                replies({{"Зрозуміло", 3}});
                break;
            case 6:
                bubble(root, "Останнє: на ПК з Claude Code виконай", 110, 24, 200);
                bubble(root, "npx clawd-bridge setup", 110, 72, 200, col::card2, col::yellow);
                bubble(root, "і я покажу код для під'єднання.", 110, 112, 200);
                replies({{"Пізніше", 7}, {"Готово", 7}});
                break;
            case 7:
                app.settings.first_run_done = true;
                app.saved_changed();
                if (shell) {
                    Shell *sh = shell;
                    defer([sh]() { sh->restart(); });
                }
                break;
        }
    }

    void replies(std::initializer_list<std::pair<const char *, int>> rs) {
        int n = (int)rs.size(), w = n == 1 ? 140 : 110, gap = 10;
        int x = W - 12 - n * w - (n - 1) * gap;
        int i = 0;
        for (auto &r : rs) {
            lv_obj_t *b = button(root, r.first, x + i * (w + gap), 202, w, 32, i == n - 1 ? col::clawd : col::card,
                                 i == n - 1 ? col::bg : col::ink, reply_cb, this, F14);
            lv_obj_set_user_data(b, (void *)(intptr_t)r.second);
            i++;
        }
    }

    static void reply_cb(lv_event_t *e) {
        auto *s = static_cast<FirstRunScreen *>(lv_event_get_user_data(e));
        int next = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s, next]() { s->step(next); });
    }

private:
    std::unique_ptr<ClawdView> cv_;
    std::string letter_;
    int step_ = 0;
};

}  // namespace

std::unique_ptr<Screen> make_settings(App &a) { return std::unique_ptr<Screen>(new SettingsScreen(a)); }
std::unique_ptr<Screen> make_first_run(App &a) { return std::unique_ptr<Screen>(new FirstRunScreen(a)); }

}  // namespace ui
