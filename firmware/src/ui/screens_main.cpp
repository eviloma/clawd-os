// Home (D-08), Limits (D-09), Notifications history (D-10).
#include <stdio.h>
#include "clawd.h"
#include "core/fmt.h"
#include "room.h"
#include "screens.h"
#include "theme.h"
#include "widgets.h"

namespace ui {

using namespace clawd;

// ================================================================ Home

namespace {

const char *const kIdleLines[] = {"Привіт!", "Що робимо?", "Я тут :)", "Може, перерва?", "Люблю код",
                                  "Чаю?", "Обійми!", "Гарного дня!"};

class HomeScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override { root = r; }

    std::string scene_key() const {
        char b[160];
        const Session *s = app.active_session();
        bool paired = !app.settings.pair_token.empty();
        int scene = 0;
        if (app.pet.sleeping || app.sys.night) scene = 1;
        else if (!app.sys.wifi && !app.sys.usb_bridge) scene = 2;
        else if (!paired) scene = 3;
        else if (!app.sys.bridge) scene = 4;
        else if (s && s->state == SessionState::Waiting) scene = 5;
        else if (app.claude_working()) scene = 6;
        snprintf(b, sizeof b, "%d|%d|%d|%d|%u|%d|%d|%d", scene, (int)sky_for(app), app.weather.valid ? app.weather.code : -1,
                 (int)app.season(), (unsigned)app.pet.room_items, app.outfit(), (int)app.eco.emotion(),
                 (int)app.holiday());
        return b;
    }

    void update() override {
        std::string k = scene_key();
        if (k != key_) {
            key_ = k;
            rebuild();
        }
        // live bubble text while working
        if (bubble_) {
            const Session *s = app.active_session();
            if (scene_ == 6 && s) bubble_set(bubble_, utf8_ellipsize(s->activity.empty() ? "Працюю…" : s->activity, 24));
        }
        if (talk_until_ && lv_tick_get() > talk_until_) {
            talk_until_ = 0;
            key_.clear();
        }
    }

    void rebuild() {
        cv_.reset();
        lv_obj_clean(root);
        bubble_ = nullptr;
        build_room(root, app);
        scene_ = key_.empty() ? 0 : key_[0] - '0';
        Emotion emo = app.eco.emotion();
        int outfit = app.outfit();
        std::string say;
        uint32_t bub_bg = col::card, bub_fg = col::ink;
        int cx = 98, cy = 68;
        Pose pose = Pose::Stand;
        switch (scene_) {
            case 1: {  // night: Clawd sleeps on a bed
                box(root, 70, 150, 150, 22, 0x585b9c, 8);
                box(root, 64, 134, 30, 22, col::white, 8);
                box(root, 70, 166, 8, 12, col::wood, 2);
                box(root, 212, 166, 8, 12, col::wood, 2);
                cx = 86;
                cy = 70;
                emo = Emotion::Sleep;
                pose = Pose::Sit;
                break;
            }
            case 2:  // no Wi-Fi: holding an antenna
                pose = Pose::HoldUp;
                emo = Emotion::Worried;
                say = "Шукаю Wi-Fi…";
                {
                    static const lv_point_precise_t ant[] = {{0, 0}, {0, 44}};
                    lv_obj_t *l = line(root, ant, 2, 3, col::muted);
                    lv_obj_set_pos(l, 160, 22);
                    circle(root, 160, 22, 5, col::red);
                }
                break;
            case 3:  // never paired
                emo = Emotion::Normal;
                say = "Під'єднай мене до ПК";
                break;
            case 4: {  // PC bridge offline: unplugged cable on the floor
                emo = Emotion::Sad;
                say = "ПК не на зв'язку";
                static const lv_point_precise_t cable[] = {{0, 0}, {30, 6}, {60, 2}, {84, 10}};
                lv_obj_t *l = line(root, cable, 4, 4, col::muted);
                lv_obj_set_pos(l, 200, 196);
                box(root, 282, 200, 16, 12, col::card2, 3);
                box(root, 296, 202, 6, 3, col::muted, 1);
                box(root, 296, 207, 6, 3, col::muted, 1);
                break;
            }
            case 5:  // waiting for the user in the terminal
                emo = Emotion::Surprised;
                pose = Pose::Wave;
                say = "Claude чекає на тебе";
                bub_bg = col::yellow;
                bub_fg = col::bg;
                break;
            case 6:  // working: at the laptop
                prop_desk_laptop(root, 206, 112, true);
                emo = emo == Emotion::Sad ? Emotion::Normal : Emotion::Happy;
                pose = Pose::Work;
                cx = 92;
                say = "Працюю…";
                break;
            default: {
                Holiday h = app.holiday();
                if (h != Holiday::None) say = holiday_greeting(h);
                else if (emo == Emotion::Sad) say = app.pet.food < 20 ? "Я голодний…" : "Пограєш зі мною?";
                else if (emo == Emotion::Tired) say = "Втомився…";
                break;
            }
        }
        if (talk_until_ && scene_ == 0) {
            say = talk_;
            emo = Emotion::Happy;
            pose = talk_pose_;
        }
        cv_.reset(new ClawdView(root, cx, cy, 100));
        cv_->set_emotion(emo);
        cv_->set_pose(pose);
        cv_->set_outfit(outfit);
        cv_->set_bob(scene_ == 0 || scene_ == 3);
        lv_obj_add_flag(cv_->root(), LV_OBJ_FLAG_CLICKABLE);
        // a stroke that starts on Clawd pets him instead of turning the carousel (D-70)
        lv_obj_remove_flag(cv_->root(), LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(cv_->root(), touch_cb, LV_EVENT_ALL, this);
        if (spin_) {  // 5 quick taps: a spinning top
            spin_ = false;
            // a fast side-to-side whirl (rotating the whole Clawd would need a ~50 KB layer)
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, cv_->root());
            lv_anim_set_exec_cb(&a, [](void *p, int32_t v) { lv_obj_set_style_translate_x((lv_obj_t *)p, v, 0); });
            lv_anim_set_values(&a, -14, 14);
            lv_anim_set_duration(&a, 90);
            lv_anim_set_playback_duration(&a, 90);
            lv_anim_set_repeat_count(&a, 7);
            lv_anim_start(&a);
        }
        if (!say.empty()) {
            int bx = cx - 34;
            if (bx < 8) bx = 8;
            // one line, entirely above Clawd (and his hat)
            bubble_ = bubble(root, utf8_ellipsize(say, 24).c_str(), bx, 22, 230, bub_bg, bub_fg, 60);
            lv_obj_update_layout(bubble_);
            int by = cy - 2 - lv_obj_get_height(bubble_);
            lv_obj_set_y(bubble_, by < 22 ? 22 : by);
        }
    }

    // ---------------------------------------------------------- touching Clawd (D-70, П1: reactions only)
    void react(const char *say, Pose pose, uint32_t ms) {
        talk_ = say;
        talk_pose_ = pose;
        talk_until_ = lv_tick_get() + ms;
        key_.clear();  // rebuild with the reaction (deferred, never inside the press)
        later([this]() { update(); });
    }
    void heart(int x, int y, uint32_t delay) {
        lv_obj_t *h = panel(root, x, y, 18, 16);
        lv_obj_add_flag(h, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        circle(h, 5, 5, 5, col::pink);
        circle(h, 13, 5, 5, col::pink);
        lv_obj_t *t = box(h, 4, 4, 10, 10, col::pink, 1);
        lv_obj_set_style_transform_pivot_x(t, 5, 0);
        lv_obj_set_style_transform_pivot_y(t, 5, 0);
        lv_obj_set_style_transform_rotation(t, 450, 0);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, h);
        lv_anim_set_exec_cb(&a, [](void *o, int32_t v) {
            lv_obj_set_style_translate_y((lv_obj_t *)o, -v, 0);
            lv_obj_set_style_opa((lv_obj_t *)o, (lv_opa_t)(255 - v * 6), 0);
        });
        lv_anim_set_values(&a, 0, 40);
        lv_anim_set_delay(&a, delay);
        lv_anim_set_duration(&a, 900);
        lv_anim_start(&a);
    }
    static void touch_cb(lv_event_t *e) {
        // LV_EVENT_ALL also delivers DELETE after the Screen object is gone: filter first
        lv_event_code_t code = lv_event_get_code(e);
        if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_LONG_PRESSED &&
            code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST && code != LV_EVENT_CLICKED)
            return;
        auto *self = static_cast<HomeScreen *>(lv_event_get_user_data(e));
        if (self->scene_ != 0 || !self->cv_) return;
        lv_point_t p;
        lv_indev_get_point(lv_indev_active(), &p);
        if (code == LV_EVENT_PRESSED) {
            self->p0_ = p;
            self->petting_ = self->hugging_ = false;
        } else if (code == LV_EVENT_PRESSING) {
            int dx = p.x - self->p0_.x, dy = p.y - self->p0_.y;
            if (!self->petting_ && !self->hugging_ && dx * dx + dy * dy > 15 * 15) {
                self->petting_ = true;  // stroking: squints, hearts float up
                self->cv_->set_emotion(Emotion::Happy);
                int hx = self->cv_->head_x(), hy = self->cv_->head_y();
                for (int i = 0; i < 3; i++) self->heart(hx - 30 + i * 24, hy - 10 - (i % 2) * 10, i * 150);
                if (self->bubble_) bubble_set(self->bubble_, "Мррр…");
            }
        } else if (code == LV_EVENT_LONG_PRESSED) {
            if (!self->petting_) {
                self->hugging_ = true;  // holding: hugs the finger
                self->cv_->set_emotion(Emotion::Happy);
                self->cv_->set_pose(Pose::HoldUp);
            }
        } else if (code == LV_EVENT_RELEASED) {
            uint32_t now = lv_tick_get();
            if (self->petting_) {
                self->taps_ = 0;
                self->react("Мррр…", Pose::Stand, 2000);
            } else if (self->hugging_) {
                self->taps_ = 0;
                self->react("Обіймашки!", Pose::HoldUp, 2000);
            } else {
                self->taps_ = now - self->last_tap_ < 600 ? self->taps_ + 1 : 1;
                self->last_tap_ = now;
                if (self->taps_ >= 5) {
                    self->taps_ = 0;
                    self->spin_ = true;
                    self->react("Ві-і-і-і!", Pose::Wave, 2000);
                } else if (self->taps_ == 1) {
                    self->react(kIdleLines[lv_rand(0, sizeof kIdleLines / sizeof kIdleLines[0] - 1)], Pose::Jump, 3000);
                } else {
                    self->react("Хі-хі!", Pose::Jump, 1500);
                }
            }
        }
    }

private:
    std::unique_ptr<ClawdView> cv_;
    std::string key_, talk_;
    lv_obj_t *bubble_ = nullptr;
    int scene_ = 0;
    uint32_t talk_until_ = 0, last_tap_ = 0;
    Pose talk_pose_ = Pose::Wave;
    lv_point_t p0_ = {0, 0};
    bool petting_ = false, hugging_ = false, spin_ = false;
    int taps_ = 0;
};

// ================================================================ Limits

class LimitsScreen : public Screen {
public:
    using Screen::Screen;
    struct Card {
        lv_obj_t *card, *pct, *bar, *pace, *sub;
    };

    Card make_card(int y, const char *name) {
        Card k;
        k.card = box(root, 12, y, 296, 66, col::card, 16);
        label(k.card, name, F12, col::ink, 12, 8);
        k.pct = label(k.card, "", F16, col::ink, 0, 4);
        lv_obj_align(k.pct, LV_ALIGN_TOP_RIGHT, -12, 4);
        k.bar = bar(k.card, 12, 28, 272, 10, col::bg, col::clawd);
        k.pace = box(k.card, 12, 25, 2, 16, col::ink, 1);
        k.sub = label_box(k.card, "", F12, col::muted, 12, 44, 272);
        return k;
    }

    void build(lv_obj_t *r) override {
        root = r;
        title(root, "Ліміти Claude");
        mini_ = nullptr;
        five_ = make_card(56, "5 годин");
        week_ = make_card(130, "7 днів");
        empty_ = panel(root, 0, 50, W, 160);
        lv_obj_set_style_bg_color(empty_, c(col::bg), 0);
        lv_obj_set_style_bg_opa(empty_, LV_OPA_COVER, 0);
        empty_state(empty_, 40, "Поки немає даних",
                    "Ліміти з'являться після першої відповіді Claude Code. Потрібна підписка Pro, Max або Ultra.");
    }

    void fill(Card &k, const LimitWindow &w, int64_t window, uint32_t base, bool long_window) {
        if (!w.valid) {
            set_text(k.pct, "—");
            bar_set(k.bar, 0, base);
            set_text(k.sub, "немає даних");
            lv_obj_add_flag(k.pace, LV_OBJ_FLAG_HIDDEN);
            return;
        }
        Level lv = limit_level(w.pct);
        uint32_t colr = lv == Level::Danger ? col::red : lv == Level::Warn ? col::yellow : base;
        char b[16];
        snprintf(b, sizeof b, "%.0f%%", w.pct);
        set_text(k.pct, b);
        lv_obj_set_style_text_color(k.pct, c(lv == Level::Ok ? col::ink : colr), 0);
        bar_set(k.bar, (int)(w.pct * 10), colr);
        float pace = limit_pace(w, app.now, window);
        lv_obj_remove_flag(k.pace, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_x(k.pace, 12 + (int)(pace * 270));
        set_text(k.sub, limit_reset_text(w, app.now, app.settings.tz, long_window));
        lv_obj_set_style_border_width(k.card, lv == Level::Danger ? 2 : 0, 0);
        lv_obj_set_style_border_color(k.card, c(col::red), 0);
    }

    void update() override {
        const Limits &l = app.limits;
        bool any = l.five_hour.valid || l.seven_day.valid;
        for (lv_obj_t *cd : {five_.card, week_.card}) {
            if (any) lv_obj_remove_flag(cd, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(cd, LV_OBJ_FLAG_HIDDEN);
        }
        if (any) lv_obj_add_flag(empty_, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(empty_, LV_OBJ_FLAG_HIDDEN);
        fill(five_, l.five_hour, 5 * 3600, col::clawd, false);
        fill(week_, l.seven_day, 7 * 86400, col::accent, true);
        float worst = l.five_hour.valid ? l.five_hour.pct : 0;
        if (l.seven_day.valid && l.seven_day.pct > worst) worst = l.seven_day.pct;
        int state = !any ? 0 : worst >= 90 ? 2 : worst >= 80 ? 1 : 0;
        if (state != mini_state_ || !mini_) {
            mini_state_ = state;
            if (mini_) lv_obj_delete(mini_);
            mini_ = mini_clawd(root, 268, 24, 40, 30, state == 2 ? Emotion::Sad : state == 1 ? Emotion::Normal : Emotion::Happy,
                               state == 2);
        }
        // stale marker (D-34): data older than 15 min
        if (any && app.now - l.at > 15 * 60 && l.at) {
            std::string s = "станом на " + hhmm(to_local(l.at, app.settings.tz));
            if (!stale_) stale_ = label_box(root, "", F12, col::muted, 160, 30, 100, LV_TEXT_ALIGN_RIGHT);
            set_text(stale_, s);
        } else if (stale_) {
            set_text(stale_, "");
        }
    }

private:
    Card five_{}, week_{};
    lv_obj_t *mini_ = nullptr, *empty_ = nullptr, *stale_ = nullptr;
    int mini_state_ = -1;
};

// ================================================================ Notifications (history as chat)

class NotifyScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override {
        root = r;
        title(root, "Сповіщення");
        mini_clawd(root, 268, 24, 40, 30, Emotion::Normal);
        list_ = panel(root, 0, 52, W, 152);
        lv_obj_set_style_pad_bottom(list_, 8, 0);
        lv_obj_add_flag(list_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(list_, LV_OBJ_FLAG_CLICKABLE);  // scrolling starts only on a clickable object
        lv_obj_set_scroll_dir(list_, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(list_, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(list_, 6, 0);
        lv_obj_set_style_pad_hor(list_, 12, 0);
        app.unread_events = 0;
    }

    void update() override {
        if (app.unread_events) app.unread_events = 0;
        char key[32];
        snprintf(key, sizeof key, "%d|%lld|%d", (int)app.events.size(),
                 (long long)(app.events.empty() ? 0 : app.events.front().at), app.local.min);
        if (key == key_) return;
        key_ = key;
        lv_obj_clean(list_);
        if (app.events.empty()) {
            lv_obj_t *e = panel(list_, 0, 0, W - 24, 140);
            empty_state(e, 30, "Тиша і спокій", "Тут Clawd розповідатиме, що зробив Claude Code: готово, питання, помилки.");
            return;
        }
        for (auto &ev : app.events) {
            uint32_t stripe = ev.kind == EventKind::Done    ? col::green
                              : ev.kind == EventKind::Asks  ? col::yellow
                              : ev.kind == EventKind::Error ? col::red
                              : ev.kind == EventKind::Limit ? col::peach
                                                            : col::accent;
            lv_obj_t *row = box(list_, 0, 0, W - 24, LV_SIZE_CONTENT, col::card, 12);
            lv_obj_set_style_pad_all(row, 8, 0);
            lv_obj_set_style_pad_left(row, 12, 0);
            // colour stripe along the whole left edge of the card
            lv_obj_set_style_border_side(row, LV_BORDER_SIDE_LEFT, 0);
            lv_obj_set_style_border_width(row, 4, 0);
            lv_obj_set_style_border_color(row, c(stripe), 0);
            std::string head = ev.project.empty() ? "Claude" : ev.project;
            label(row, utf8_ellipsize(head, 22).c_str(), F12, col::muted, 0, 0);
            std::string ago = hhmm(to_local(ev.at, app.settings.tz));
            lv_obj_t *t = label(row, ago.c_str(), F12, col::muted, 0, 0);
            lv_obj_align(t, LV_ALIGN_TOP_RIGHT, 0, 0);
            lv_obj_t *tx = label_box(row, ev.text.c_str(), F14, col::ink, 0, 18, W - 46, LV_TEXT_ALIGN_LEFT, true);
            (void)tx;
        }
    }

private:
    lv_obj_t *list_ = nullptr;
    std::string key_;
};

}  // namespace

std::unique_ptr<Screen> make_home(App &a) { return std::unique_ptr<Screen>(new HomeScreen(a)); }
std::unique_ptr<Screen> make_limits(App &a) { return std::unique_ptr<Screen>(new LimitsScreen(a)); }
std::unique_ptr<Screen> make_notify(App &a) { return std::unique_ptr<Screen>(new NotifyScreen(a)); }

}  // namespace ui
