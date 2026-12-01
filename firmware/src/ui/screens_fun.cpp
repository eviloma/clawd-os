// Games (D-22, D-23), randomizers (D-25), photo frame (D-26), music (D-27),
// PC monitor (D-16).
#include <stdio.h>
#include <stdlib.h>
#include "clawd.h"
#include "core/fmt.h"
#include "hal/hal.h"
#include "room.h"
#include "screens.h"
#include "theme.h"
#include "widgets.h"

namespace ui {

using namespace clawd;

namespace {

int rnd(int lo, int hi) { return (int)lv_rand(lo, hi); }

// ================================================================ Games

class GamesScreen : public Screen {
public:
    using Screen::Screen;
    enum class Mode { Menu, Bugs, Jumper, Memory, Over };

    bool swipe_ok() const override { return mode_ == Mode::Menu; }
    bool status_bar() const override { return mode_ == Mode::Menu; }

    void build(lv_obj_t *r) override {
        root = r;
        menu();
    }

    void clear() {
        cv_.reset();
        lv_obj_clean(root);
        bugs_.clear();
        obstacles_.clear();
        cards_.clear();
    }

    // ---------------------------------------------------------- menu
    void menu() {
        mode_ = Mode::Menu;
        clear();
        RoomOpts o;
        o.floor_y = 150;
        o.lamp = false;
        o.decor = false;
        o.furniture = false;
        o.win_x = 246;
        o.win_y = 26;
        build_room(root, app, o);
        // TV + console
        lv_obj_t *tv = box(root, 120, 34, 104, 70, col::crust, 8);
        lv_obj_set_style_border_width(tv, 4, 0);
        lv_obj_set_style_border_color(tv, c(col::card2), 0);
        label_box(tv, "ІГРИ", F16, col::teal, 0, 20, 96, LV_TEXT_ALIGN_CENTER);
        box(root, 162, 104, 20, 8, col::card2, 2);
        box(root, 140, 136, 64, 14, col::surface2, 5);
        circle(root, 192, 143, 3, col::red);
        cv_.reset(new ClawdView(root, 22, 64, 64));
        cv_->set_emotion(Emotion::Happy);
        cv_->set_pose(Pose::Wave);
        cv_->set_outfit(app.outfit());
        cv_->set_bob(true);
        bubble(root, "Зіграємо?", 12, 30, 110, col::card, col::ink, 30);
        char b[32];
        snprintf(b, sizeof b, "%d/10 за день", app.pet.game_cookies_today);
        lv_obj_t *pill = cookie_pill(root, 226, 92, 0);
        set_text(lv_obj_get_child(pill, 1), b);
        static const char *const names[] = {"Лови баги", "Стрибун", "Пам'ять"};
        static const uint32_t cols[] = {col::green, col::clawd, col::accent};
        for (int i = 0; i < 3; i++) {
            lv_obj_t *bt = button(root, names[i], 8 + i * 92, 166, 86, 36, cols[i], col::bg, start_cb, this, F14);
            lv_obj_set_user_data(bt, (void *)(intptr_t)i);
        }
    }

    static void start_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s, i]() {
            if (i == 0) s->start_bugs();
            else if (i == 1) s->start_jumper();
            else s->start_memory();
        });
    }

    void hud(const char *name) {
        hud_ = label(root, name, F12, col::muted, 10, 4);
        score_ = label_box(root, "", F12, col::ink, 170, 4, 140, LV_TEXT_ALIGN_RIGHT);
        button(root, LV_SYMBOL_CLOSE, 284, 206, 28, 28, col::card, col::muted, quit_cb, this, &lv_font_montserrat_14);
    }
    static void quit_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        s->later([s]() { s->game_over(); });
    }

    // ---------------------------------------------------------- Bug catcher
    struct Bug {
        lv_obj_t *o;
        int hp;
        uint32_t ttl;
    };
    void start_bugs() {
        mode_ = Mode::Bugs;
        clear();
        hud("Лови баги");
        // the laptop screen
        lv_obj_t *lid = box(root, 10, 22, 300, 176, col::surface2, 10);
        field_ = box(lid, 6, 6, 288, 164, col::crust, 6);
        lv_obj_set_style_clip_corner(field_, true, 0);
        box(root, 0, 198, 320, 8, col::card2, 3);
        score_v_ = 0;
        lives_ = 3;
        spawn_ms_ = 0;
        speed_ = 1.0f;
        bugs_caught_ = 0;
        update_hud();
    }
    void spawn_bug() {
        bool red = rnd(0, 5) == 0;
        lv_obj_t *b = box(field_, rnd(4, 250), rnd(4, 128), 30, 26, red ? col::red : col::green, 12);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(b, 8);
        box(b, 7, 7, 4, 4, col::bg, 2);
        box(b, 19, 7, 4, 4, col::bg, 2);
        for (int i = 0; i < 3; i++) {
            box(b, -3, 6 + i * 6, 4, 2, col::bg, 1);
            box(b, 29, 6 + i * 6, 4, 2, col::bg, 1);
        }
        lv_obj_add_flag(b, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        lv_obj_add_event_cb(b, bug_cb, LV_EVENT_PRESSED, this);
        bugs_.push_back({b, red ? 3 : 1, (uint32_t)(1800 / speed_)});
    }
    static void bug_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        lv_obj_t *o = (lv_obj_t *)lv_event_get_current_target(e);
        for (auto &b : s->bugs_)
            if (b.o == o && b.hp > 0) {
                b.hp--;
                if (b.hp == 0) {
                    s->score_v_ += lv_obj_get_style_bg_color(o, 0).red > 200 ? 3 : 1;
                    s->bugs_caught_++;
                    b.ttl = 0;
                    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
                    hal::beep(1760, 30);
                } else {
                    lv_obj_set_style_opa(o, LV_OPA_COVER - (3 - b.hp) * 60, 0);
                }
                s->update_hud();
            }
    }
    void frame_bugs(uint32_t dt) {
        spawn_ms_ += dt;
        if (spawn_ms_ > (uint32_t)(900 / speed_)) {
            spawn_ms_ = 0;
            if (bugs_.size() < 5) spawn_bug();
        }
        for (size_t i = 0; i < bugs_.size();) {
            Bug &b = bugs_[i];
            if (b.hp > 0) {
                if (b.ttl > dt) b.ttl -= dt;
                else {
                    b.ttl = 0;
                    lives_--;
                    b.hp = 0;
                    update_hud();
                }
            }
            if (b.hp == 0) {
                lv_obj_delete(b.o);
                bugs_.erase(bugs_.begin() + i);
            } else {
                i++;
            }
        }
        speed_ = 1.0f + score_v_ / 25.0f;
        if (lives_ <= 0) game_over();
    }

    // ---------------------------------------------------------- Jumper
    struct Obstacle {
        lv_obj_t *o;
        float x;
        bool token;
    };
    void start_jumper() {
        mode_ = Mode::Jumper;
        clear();
        // corridor
        box(root, 0, 160, W, 80, col::floor);
        for (int i = 0; i < 4; i++) box(root, 20 + i * 80, 40, 40, 50, col::card, 6);  // doors / frames
        hud("Стрибун Clawd");
        cv_.reset(new ClawdView(root, 40, 120, 36));
        cv_->set_emotion(Emotion::Happy);
        cv_->set_outfit(app.outfit());
        py_ = 0;
        vy_ = 0;
        score_v_ = 0;
        dist_ = 0;
        next_ob_ = 600;
        pressed_ms_ = 0;
        lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(root, jump_cb, LV_EVENT_PRESSED, this);
        lv_obj_add_event_cb(root, jump_cb, LV_EVENT_RELEASED, this);
        update_hud();
    }
    static void jump_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        if (s->mode_ != Mode::Jumper) return;
        if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
            if (s->py_ <= 0.01f) {
                s->vy_ = 330;  // px/s
                s->holding_ = true;
                s->pressed_ms_ = 0;
            }
        } else {
            s->holding_ = false;
        }
    }
    void frame_jumper(uint32_t dt) {
        float t = dt / 1000.0f;
        // long press = higher jump: keep a little lift for up to 220 ms
        if (holding_ && vy_ > 0) {
            pressed_ms_ += dt;
            if (pressed_ms_ < 220) vy_ += 900 * t;
        }
        vy_ -= 1300 * t;
        py_ += vy_ * t;
        if (py_ <= 0) {
            py_ = 0;
            vy_ = 0;
        }
        cv_->set_pos(40, 120 - (int)py_);
        cv_->set_pose(py_ > 0 ? Pose::Jump : Pose::Stand);
        float speed = 150 + dist_ / 40.0f;
        dist_ += speed * t;
        next_ob_ -= speed * t;
        if (next_ob_ <= 0) {
            bool token = rnd(0, 2) == 0;
            lv_obj_t *o = token ? circle(root, 330, 96, 7, col::yellow) : box(root, 330, 140, 18, 22, col::card2, 4);
            obstacles_.push_back({o, 330, token});
            next_ob_ = rnd(160, 300);
        }
        for (size_t i = 0; i < obstacles_.size();) {
            Obstacle &ob = obstacles_[i];
            ob.x -= speed * t;
            lv_obj_set_x(ob.o, (int)ob.x);
            // Clawd body box at 36%: x 45..85, feet y 120+39=159 minus py
            int cx0 = 46, cx1 = 82, cy1 = 120 + 37 - (int)py_, cy0 = 120 + 10 - (int)py_;
            int ox0 = (int)ob.x, ox1 = ox0 + (ob.token ? 14 : 18);
            int oy0 = ob.token ? 89 : 140, oy1 = ob.token ? 103 : 162;
            bool hit = ox1 > cx0 && ox0 < cx1 && oy1 > cy0 && oy0 < cy1;
            if (hit && ob.token) {
                score_v_ += 5;
                hal::beep(1568, 30);
                lv_obj_delete(ob.o);
                obstacles_.erase(obstacles_.begin() + i);
                continue;
            }
            if (hit) {
                game_over();
                return;
            }
            if (ob.x < -30) {
                lv_obj_delete(ob.o);
                obstacles_.erase(obstacles_.begin() + i);
                continue;
            }
            i++;
        }
        update_hud();
    }

    // ---------------------------------------------------------- Memory
    struct Card {
        lv_obj_t *o;
        int sym;
        bool open, done;
    };
    void start_memory() {
        mode_ = Mode::Memory;
        clear();
        box(root, 0, 0, W, H, col::floor);
        box(root, 14, 24, 292, 178, 0x7c5c9c, 18, LV_OPA_50);  // rug
        hud("Пам'ять");
        int syms[12];
        for (int i = 0; i < 12; i++) syms[i] = i / 2;
        for (int i = 11; i > 0; i--) {
            int j = rnd(0, i);
            int t = syms[i];
            syms[i] = syms[j];
            syms[j] = t;
        }
        for (int i = 0; i < 12; i++) {
            lv_obj_t *o = box(root, 26 + (i % 4) * 70, 32 + (i / 4) * 56, 62, 50, col::card, 10);
            lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(o, (void *)(intptr_t)i);
            lv_obj_add_event_cb(o, card_cb, LV_EVENT_CLICKED, this);
            box(o, 25, 19, 12, 12, col::card2, 6);
            cards_.push_back({o, syms[i], false, false});
        }
        moves_ = 0;
        first_ = -1;
        second_ = -1;
        flip_back_ms_ = 0;
        update_hud();
    }
    void show_card(Card &k, bool open) {
        static const uint32_t cs[] = {col::red, col::green, col::blue, col::yellow, col::pink, col::teal};
        static const char *const sy[] = {LV_SYMBOL_HOME, LV_SYMBOL_AUDIO, LV_SYMBOL_BELL, LV_SYMBOL_CHARGE,
                                         LV_SYMBOL_IMAGE, LV_SYMBOL_GPS};
        lv_obj_clean(k.o);
        k.open = open;
        if (open) {
            lv_obj_set_style_bg_color(k.o, c(cs[k.sym]), 0);
            lv_obj_center(label(k.o, sy[k.sym], &lv_font_montserrat_20, col::bg));
        } else {
            lv_obj_set_style_bg_color(k.o, c(col::card), 0);
            box(k.o, 25, 19, 12, 12, col::card2, 6);
        }
    }
    static void card_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s, i]() { s->tap_card(i); });
    }
    void tap_card(int i) {
        if (mode_ != Mode::Memory || flip_back_ms_ || cards_[i].open || cards_[i].done) return;
        show_card(cards_[i], true);
        if (first_ < 0) {
            first_ = i;
            return;
        }
        second_ = i;
        moves_++;
        if (cards_[first_].sym == cards_[second_].sym) {
            cards_[first_].done = cards_[second_].done = true;
            first_ = second_ = -1;
            hal::beep(1568, 40);
            int done = 0;
            for (auto &k : cards_) done += k.done;
            if (done == 12) {
                score_v_ = moves_;
                game_over();
                return;
            }
        } else {
            flip_back_ms_ = 700;
        }
        update_hud();
    }
    void frame_memory(uint32_t dt) {
        if (!flip_back_ms_) return;
        if (flip_back_ms_ > dt) {
            flip_back_ms_ -= dt;
            return;
        }
        flip_back_ms_ = 0;
        show_card(cards_[first_], false);
        show_card(cards_[second_], false);
        first_ = second_ = -1;
    }

    // ---------------------------------------------------------- common
    void update_hud() {
        char b[48];
        if (mode_ == Mode::Bugs) snprintf(b, sizeof b, "%d  ·  життя %d", score_v_, lives_);
        else if (mode_ == Mode::Jumper) snprintf(b, sizeof b, "%d м  ·  +%d", (int)(dist_ / 10), score_v_);
        else snprintf(b, sizeof b, "ходів %d", moves_);
        if (score_) set_text(score_, b);
    }

    void game_over() {
        if (mode_ == Mode::Over || mode_ == Mode::Menu) return;
        Mode was = mode_;
        int cookies = 0, bugs = 0;
        char line[64];
        if (was == Mode::Bugs) {
            cookies = score_v_ / 4;
            bugs = bugs_caught_;
            snprintf(line, sizeof line, "Зловлено багів: %d", bugs_caught_);
        } else if (was == Mode::Jumper) {
            int pts = (int)(dist_ / 10) + score_v_;
            cookies = pts / 60;
            snprintf(line, sizeof line, "Пробіг %d м, токенів %d", (int)(dist_ / 10), score_v_ / 5);
        } else {
            int done = 0;
            for (auto &k : cards_) done += k.done;
            cookies = done == 12 ? (moves_ <= 8 ? 6 : moves_ <= 12 ? 4 : 2) : 0;
            snprintf(line, sizeof line, done == 12 ? "Усі пари за %d ходів" : "Знайдено пар: %d", done == 12 ? moves_ : done / 2);
        }
        int before = app.pet.cookies;
        app.game_over(cookies, bugs);
        int got = (int)app.pet.cookies - before;
        mode_ = Mode::Over;
        lv_obj_remove_event_cb(root, jump_cb);
        clear();
        cv_.reset(new ClawdView(root, 98, 30, 100));
        cv_->set_emotion(Emotion::Happy);
        cv_->set_pose(Pose::Jump);
        cv_->set_outfit(app.outfit());
        label_box(root, line, F16, col::ink, 0, 142, W, LV_TEXT_ALIGN_CENTER);
        char b[48];
        if (got > 0) snprintf(b, sizeof b, "+%d %s", got, plural(got, "печиво", "печива", "печив"));
        else snprintf(b, sizeof b, app.pet.game_cookies_today >= 10 ? "На сьогодні печиво скінчилось" : "Майже! Ще раз?");
        label_box(root, b, F14, got > 0 ? col::yellow : col::muted, 0, 166, W, LV_TEXT_ALIGN_CENTER);
        replay_ = was;
        button(root, "Ще раз", 70, 192, 86, 34, col::clawd, col::bg, again_cb, this, F14);
        button(root, "Меню", 164, 192, 86, 34, col::card, col::ink, menu_cb, this, F14);
    }
    static void again_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        s->later([s]() {
            if (s->replay_ == Mode::Bugs) s->start_bugs();
            else if (s->replay_ == Mode::Jumper) s->start_jumper();
            else s->start_memory();
        });
    }
    static void menu_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        s->later([s]() { s->menu(); });
    }

    void frame(uint32_t dt) override {
        if (dt > 100) dt = 100;
        switch (mode_) {
            case Mode::Bugs: frame_bugs(dt); break;
            case Mode::Jumper: frame_jumper(dt); break;
            case Mode::Memory: frame_memory(dt); break;
            default: break;
        }
    }

private:
    Mode mode_ = Mode::Menu, replay_ = Mode::Bugs;
    std::unique_ptr<ClawdView> cv_;
    lv_obj_t *field_ = nullptr, *hud_ = nullptr, *score_ = nullptr;
    std::vector<Bug> bugs_;
    std::vector<Obstacle> obstacles_;
    std::vector<Card> cards_;
    int score_v_ = 0, lives_ = 3, bugs_caught_ = 0, moves_ = 0, first_ = -1, second_ = -1;
    uint32_t spawn_ms_ = 0, flip_back_ms_ = 0, pressed_ms_ = 0;
    float speed_ = 1, py_ = 0, vy_ = 0, dist_ = 0, next_ob_ = 0;
    bool holding_ = false;
};

// ================================================================ Randomizers

class OracleScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override {
        root = r;
        menu();
    }

    void menu() {
        cv_.reset();
        lv_obj_clean(root);
        spinning_ = 0;
        title(root, "Рандомайзери");
        static const char *const names[] = {"Монетка", "Кубик", "Так чи ні", "Число"};
        static const char *const subs[] = {"орел / решка", "1–6", "відповідь Clawd", nullptr};
        static const uint32_t cols[] = {col::yellow, col::accent, col::green, col::blue};
        for (int i = 0; i < 4; i++) {
            lv_obj_t *t = box(root, 12 + (i % 2) * 150, 54 + (i / 2) * 72, 142, 64, col::card, 16);
            lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_bg_color(t, c(col::card2), LV_STATE_PRESSED);
            lv_obj_set_user_data(t, (void *)(intptr_t)i);
            lv_obj_add_event_cb(t, pick_cb, LV_EVENT_CLICKED, this);
            box(t, 10, 12, 10, 40, cols[i], 5);
            label(t, names[i], F16, col::ink, 30, 12);
            char b[24];
            snprintf(b, sizeof b, "1–%d", max_);
            label(t, subs[i] ? subs[i] : b, F12, col::muted, 30, 36);
        }
        // Clawd in the corner of the menu (D-25)
        cv_.reset(new ClawdView(root, 248, 14, 38));
        cv_->set_emotion(Emotion::Happy);
        cv_->set_pose(Pose::Wave);
    }

    static void pick_cb(lv_event_t *e) {
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s, i]() { s->roll(i); });
    }

    std::string value(int kind) {
        switch (kind) {
            case 0: return rnd(0, 1) ? "Орел" : "Решка";
            case 1: return std::to_string(rnd(1, 6));
            case 2: {
                static const char *const a[] = {"Так!", "Ні", "Так", "Скоріше ні", "Звісно!", "Не зараз"};
                return a[rnd(0, 5)];
            }
            default: return std::to_string(rnd(1, max_));
        }
    }

    void roll(int kind) {
        kind_ = kind;
        cv_.reset();
        lv_obj_clean(root);
        static const char *const names[] = {"Монетка", "Кубик", "Так чи ні", "Число"};
        title(root, names[kind]);
        // a coin, a die, a bubble or a big number (D-25)
        if (kind == 0) {
            face_ = circle(root, 100, 92, 46, col::yellow);
            lv_obj_set_style_border_width(face_, 5, 0);
            lv_obj_set_style_border_color(face_, c(0xd9b45a), 0);
            result_ = label_box(face_, "", F20, col::brown, 0, 30, 92, LV_TEXT_ALIGN_CENTER);
        } else if (kind == 1) {
            face_ = box(root, 56, 48, 88, 88, col::white, 18);
            result_ = label(face_, "", F12, col::white, 0, 0);  // value only; pips are drawn
            lv_obj_add_flag(result_, LV_OBJ_FLAG_HIDDEN);
        } else if (kind == 2) {
            face_ = box(root, 20, 56, 170, 70, col::card, 20);
            result_ = label_box(face_, "", F20, col::ink, 0, 22, 170, LV_TEXT_ALIGN_CENTER);
        } else {
            face_ = nullptr;
            result_ = label_box(root, "", F54, col::ink, 0, 52, 200, LV_TEXT_ALIGN_CENTER);
        }
        cv_.reset(new ClawdView(root, 196, 70, 80));
        cv_->set_emotion(Emotion::Surprised);
        cv_->set_pose(Pose::HoldUp);
        spinning_ = 700;
        final_ = value(kind);
        button(root, "Ще", 20, 164, 80, 34, col::clawd, col::bg, again_cb, this, F14);
        button(root, "Назад", 108, 164, 80, 34, col::card, col::ink, back_cb, this, F14);
        if (kind == 3) {
            button(root, "1–10", 20, 124, 52, 28, max_ == 10 ? col::accent : col::card, max_ == 10 ? col::bg : col::ink, max_cb, this, F12);
            button(root, "1–100", 78, 124, 60, 28, max_ == 100 ? col::accent : col::card, max_ == 100 ? col::bg : col::ink, max_cb, this, F12);
        }
    }

    void frame(uint32_t dt) override {
        if (!spinning_) return;
        tick_ms_ += dt;
        if (tick_ms_ > 70) {
            tick_ms_ = 0;
            show(value(kind_));
            hal::beep(900 + rnd(0, 400), 10);
        }
        if (spinning_ > dt) {
            spinning_ -= dt;
            return;
        }
        spinning_ = 0;
        show(final_);
        if (kind_ == 3 || kind_ == 2) lv_obj_set_style_text_color(result_, c(col::clawd), 0);
        if (cv_) {
            cv_->set_emotion(Emotion::Happy);
            cv_->set_pose(Pose::Jump);
        }
    }

    void show(const std::string &v) {
        set_text(result_, v);
        if (kind_ != 1 || !face_) return;
        // die pips
        lv_obj_clean(face_);
        result_ = label(face_, v.c_str(), F12, col::white, 0, 0);
        lv_obj_add_flag(result_, LV_OBJ_FLAG_HIDDEN);
        int n = atoi(v.c_str());
        static const int P[7][6][2] = {{}, {{1, 1}}, {{0, 0}, {2, 2}}, {{0, 0}, {1, 1}, {2, 2}},
                                       {{0, 0}, {2, 0}, {0, 2}, {2, 2}}, {{0, 0}, {2, 0}, {1, 1}, {0, 2}, {2, 2}},
                                       {{0, 0}, {2, 0}, {0, 1}, {2, 1}, {0, 2}, {2, 2}}};
        for (int i = 0; i < n && n <= 6; i++) circle(face_, 18 + P[n][i][0] * 26, 18 + P[n][i][1] * 26, 8, col::bg);
    }

    static void again_cb(lv_event_t *e) {
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        s->later([s]() { s->roll(s->kind_); });
    }
    static void back_cb(lv_event_t *e) {
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        s->later([s]() { s->menu(); });
    }
    static void max_cb(lv_event_t *e) {
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        s->max_ = s->max_ == 10 ? 100 : 10;
        s->later([s]() { s->roll(3); });
    }

private:
    std::unique_ptr<ClawdView> cv_;
    lv_obj_t *result_ = nullptr, *face_ = nullptr;
    int kind_ = 0, max_ = 100;
    uint32_t spinning_ = 0, tick_ms_ = 0;
    std::string final_;
};

// ================================================================ Photo frame

class PhotoScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override {
        root = r;
        photos_ = hal::list_photos();
        scene();
    }

    void scene() {
        cv_.reset();
        lv_obj_clean(root);
        full_ = false;
        RoomOpts o;
        o.window = false;
        o.lamp = false;
        o.decor = false;
        o.furniture = false;
        o.floor_y = 176;
        build_room(root, app, o);
        // wooden frame 200×120 photo (D-26)
        lv_obj_t *frame = box(root, 54, 24, 212, 132, col::wood, 6);
        lv_obj_set_style_border_width(frame, 3, 0);
        lv_obj_set_style_border_color(frame, c(0x6b4f3a), 0);
        lv_obj_add_flag(frame, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(frame, open_cb, LV_EVENT_CLICKED, this);
        if (photos_.empty()) {
            lv_obj_t *ph = box(frame, 3, 3, 200, 120, col::crust, 2);
            label_box(ph, "Фото ще немає", F14, col::muted, 0, 40, 200, LV_TEXT_ALIGN_CENTER);
            label_box(ph, "clawd.local, вкладка «Дані»", F12, col::card2, 0, 62, 200, LV_TEXT_ALIGN_CENTER);
        } else {
            std::string thumb = photos_[idx_ % photos_.size()];
            thumb = thumb.substr(0, thumb.size() - 4) + "_t.jpg";
            img_path_ = thumb;
            lv_obj_t *im = lv_image_create(frame);
            lv_image_set_src(im, img_path_.c_str());
            lv_obj_set_pos(im, 3, 3);
            lv_obj_set_size(im, 200, 120);
            lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
        }
        prop_sofa(root, 120, 168, 90);
        cv_.reset(new ClawdView(root, 128, 118, 56));
        cv_->set_emotion(Emotion::Happy);
        cv_->set_pose(Pose::Sit);
        cv_->set_outfit(app.outfit());
        static const char *const comments[] = {"Гарне фото!", "Я тут теж був?", "Обожнюю це!", "Ще одне?"};
        if (!photos_.empty()) bubble(root, comments[idx_ % 4], 196, 150, 120, col::card, col::ink, 12, false);
        if (photos_.size() > 1) {
            button(root, LV_SYMBOL_LEFT, 12, 70, 34, 40, col::card, col::ink, prev_cb, this, &lv_font_montserrat_14);
            button(root, LV_SYMBOL_RIGHT, 274, 70, 34, 40, col::card, col::ink, next_cb, this, &lv_font_montserrat_14);
        }
    }

    void fullscreen() {
        if (photos_.empty()) return;
        cv_.reset();
        lv_obj_clean(root);
        full_ = true;
        img_path_ = photos_[idx_ % photos_.size()];
        lv_obj_t *im = lv_image_create(root);
        lv_image_set_src(im, img_path_.c_str());
        lv_obj_set_pos(im, 0, 0);
        lv_obj_set_size(im, W, H);
        lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
    }

    bool status_bar() const override { return !full_; }

    void update() override {
        if (app.settings.photo_interval_s && photos_.size() > 1) {
            if (++auto_ticks_ >= app.settings.photo_interval_s * 10) {
                auto_ticks_ = 0;
                idx_++;
                full_ ? fullscreen() : scene();
            }
        }
    }

    static void open_cb(lv_event_t *e) {
        auto *s = static_cast<PhotoScreen *>(lv_event_get_user_data(e));
        s->later([s]() {
            s->fullscreen();
            lv_obj_add_event_cb(s->root, close_full_cb, LV_EVENT_CLICKED, s);
        });
    }
    static void close_full_cb(lv_event_t *e) {
        auto *s = static_cast<PhotoScreen *>(lv_event_get_user_data(e));
        if (!s->full_) return;
        s->later([s]() {
            lv_obj_remove_event_cb(s->root, close_full_cb);
            lv_obj_remove_flag(s->root, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_flag(s->root, LV_OBJ_FLAG_CLICKABLE);
            s->scene();
        });
    }
    static void prev_cb(lv_event_t *e) {
        auto *s = static_cast<PhotoScreen *>(lv_event_get_user_data(e));
        s->idx_ = s->idx_ ? s->idx_ - 1 : (int)s->photos_.size() - 1;
        s->later([s]() { s->scene(); });
    }
    static void next_cb(lv_event_t *e) {
        auto *s = static_cast<PhotoScreen *>(lv_event_get_user_data(e));
        s->idx_++;
        s->later([s]() { s->scene(); });
    }

private:
    std::unique_ptr<ClawdView> cv_;
    std::vector<std::string> photos_;
    std::string img_path_;
    int idx_ = 0, auto_ticks_ = 0;
    bool full_ = false;
};

// ================================================================ Music (Clawd-DJ)

class MusicScreen : public Screen {
public:
    using Screen::Screen;
    bool wants_media() const override { return true; }

    void build(lv_obj_t *r) override {
        root = r;
        card_ = box(root, 10, 24, 300, 60, col::card, 16);
        cover_ = box(card_, 8, 8, 44, 44, col::accent, 10);
        lv_obj_center(label(cover_, LV_SYMBOL_AUDIO, &lv_font_montserrat_20, col::bg));
        title_ = label_box(card_, "", F14, col::ink, 62, 6, 228);
        artist_ = label_box(card_, "", F12, col::muted, 62, 26, 160);
        time_ = label_box(card_, "", F12, col::muted, 220, 26, 70, LV_TEXT_ALIGN_RIGHT);
        prog_ = bar(card_, 62, 46, 228, 4, col::card2, col::accent);
        scene_ = panel(root, 0, 86, W, 90);
        int y = 176, w = 56;
        button(root, LV_SYMBOL_PREV, 160 - w - 40, y, w, 30, col::card, col::ink, cmd_cb, (void *)"prev", &lv_font_montserrat_20);
        play_ = button(root, LV_SYMBOL_PAUSE, 160 - 32, y - 2, 64, 34, col::accent, col::bg, cmd_cb, (void *)"play_pause",
                       &lv_font_montserrat_20);
        button(root, LV_SYMBOL_NEXT, 160 + 40, y, w, 30, col::card, col::ink, cmd_cb, (void *)"next", &lv_font_montserrat_20);
        lv_obj_set_user_data(root, this);
    }

    void update() override {
        const Media &m = app.media;
        bool none = m.state == MediaState::None || !app.sys.bridge;
        int pos = m.pos;
        if (m.state == MediaState::Playing) pos += (int)(app.now - m.at);
        if (m.dur && pos > m.dur) pos = m.dur;
        set_text(title_, none ? "Нічого не грає" : utf8_ellipsize(m.title, 28));
        set_text(artist_, none ? (app.sys.bridge ? "увімкни музику на ПК" : "ПК не на зв'язку") : utf8_ellipsize(m.artist, 22));
        char b[24];
        if (!none && m.dur) snprintf(b, sizeof b, "%d:%02d / %d:%02d", pos / 60, pos % 60, m.dur / 60, m.dur % 60);
        else b[0] = 0;
        set_text(time_, b);
        bar_set(prog_, m.dur ? pos * 1000 / m.dur : 0, col::accent);
        set_text(lv_obj_get_child(play_, 0), m.state == MediaState::Playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
        int st = none ? 0 : m.state == MediaState::Playing ? 2 : 1;
        if (st != state_) {
            state_ = st;
            rebuild(st);
        }
    }

    void rebuild(int st) {
        cv_.reset();
        lv_obj_clean(scene_);
        box(scene_, 0, 70, W, 20, col::floor);
        // speaker
        lv_obj_t *sp = box(scene_, 200, 6, 56, 74, col::card2, 8);
        circle(sp, 28, 22, 12, col::crust);
        circle(sp, 28, 52, 16, col::crust);
        circle(sp, 28, 52, 6, col::surface2);
        cv_.reset(new ClawdView(scene_, 70, 8, 60));
        cv_->set_emotion(st == 2 ? Emotion::Happy : st == 1 ? Emotion::Normal : Emotion::Tired);
        cv_->set_outfit(st == 2 ? 6 : app.outfit());  // headphones while playing
        cv_->set_pose(st == 2 ? Pose::Wave : Pose::Stand);
        cv_->set_bob(st == 2);
        if (st == 2) {
            for (int i = 0; i < 3; i++) {
                lv_obj_t *n = label(scene_, LV_SYMBOL_AUDIO, &lv_font_montserrat_14, i % 2 ? col::accent : col::clawd, 170 + i * 14,
                                    10 + (i % 2) * 14);
                lv_anim_t a;
                lv_anim_init(&a);
                lv_anim_set_var(&a, n);
                lv_anim_set_exec_cb(&a, [](void *o, int32_t v) { lv_obj_set_style_translate_y((lv_obj_t *)o, v, 0); });
                lv_anim_set_values(&a, 0, -8);
                lv_anim_set_duration(&a, 500 + i * 120);
                lv_anim_set_playback_duration(&a, 500 + i * 120);
                lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
                lv_anim_start(&a);
            }
        }
    }

    static void cmd_cb(lv_event_t *e) {
        lv_obj_t *b = (lv_obj_t *)lv_event_get_current_target(e);
        auto *s = static_cast<MusicScreen *>(lv_obj_get_user_data(lv_obj_get_parent(b)));
        if (s) s->app.media_cmd(static_cast<const char *>(lv_event_get_user_data(e)));
    }

private:
    lv_obj_t *card_ = nullptr, *cover_ = nullptr, *title_ = nullptr, *artist_ = nullptr, *time_ = nullptr;
    lv_obj_t *prog_ = nullptr, *scene_ = nullptr, *play_ = nullptr;
    std::unique_ptr<ClawdView> cv_;
    int state_ = -1;
};

// ================================================================ PC monitor

class PcScreen : public Screen {
public:
    using Screen::Screen;
    bool wants_pc() const override { return true; }

    struct Card {
        lv_obj_t *c, *v, *t, *b;
    };
    Card card(int y, const char *name) {
        Card k;
        k.c = box(root, 168, y, 142, 56, col::card, 14);
        label(k.c, name, F12, col::muted, 10, 6);
        k.v = label_box(k.c, "", F20, col::ink, 50, 2, 82, LV_TEXT_ALIGN_RIGHT);
        k.t = label_box(k.c, "", F12, col::muted, 10, 22, 60);
        k.b = bar(k.c, 10, 40, 122, 6, col::card2, col::blue);
        return k;
    }

    void build(lv_obj_t *r) override {
        root = r;
        cpu_ = card(24, "CPU");
        gpu_ = card(84, "GPU");
        ram_ = card(144, "RAM");
        scene_ = panel(root, 0, 20, 166, 186);
    }

    void fill(Card &k, float v, float temp, bool hot) {
        char b[16];
        if (v < 0) {
            set_text(k.v, "—");
            set_text(k.t, "");
            bar_set(k.b, 0, col::blue);
            return;
        }
        snprintf(b, sizeof b, "%.0f%%", v);
        set_text(k.v, b);
        if (temp >= 0) snprintf(b, sizeof b, "%.0f°C", temp);
        else b[0] = 0;
        set_text(k.t, b);
        bar_set(k.b, (int)(v * 10), hot ? col::red : v > 70 ? col::yellow : col::blue);
        lv_obj_set_style_border_width(k.c, hot ? 2 : 0, 0);
        lv_obj_set_style_border_color(k.c, c(col::red), 0);
    }

    void update() override {
        const PcStats &p = app.pc;
        bool ok = p.valid && app.sys.bridge && app.now - p.at < 30;
        bool cpu_hot = p.cpu >= 90 || p.cpu_temp >= 85, gpu_hot = p.gpu >= 95 || p.gpu_temp >= 83, ram_hot = p.ram >= 92;
        if (ok) {
            fill(cpu_, p.cpu, p.cpu_temp, cpu_hot);
            fill(gpu_, p.gpu, p.gpu_temp, gpu_hot);
            fill(ram_, p.ram, -1, ram_hot);
        } else {
            fill(cpu_, -1, -1, false);
            fill(gpu_, -1, -1, false);
            fill(ram_, -1, -1, false);
        }
        int load = !ok ? 0 : (cpu_hot || gpu_hot || ram_hot) ? 3 : (p.cpu > 60 || p.gpu > 60) ? 2 : 1;
        if (load != load_) {
            load_ = load;
            rebuild();
        }
    }

    void rebuild() {
        cv_.reset();
        lv_obj_clean(scene_);
        box(scene_, 0, 150, 166, 36, col::floor);
        // system unit with a fan
        lv_obj_t *pc = box(scene_, 96, 40, 56, 112, col::card2, 8);
        box(pc, 8, 10, 40, 4, col::surface2, 2);
        box(pc, 8, 18, 40, 4, col::surface2, 2);
        lv_obj_t *fan = arc_shape(pc, 10, 50, 36, 0, 300, 4, load_ >= 2 ? col::teal : col::surface2);
        if (load_ >= 1) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, fan);
            lv_anim_set_exec_cb(&a, [](void *o, int32_t v) { lv_arc_set_rotation((lv_obj_t *)o, v); });
            lv_anim_set_values(&a, 0, 360);
            lv_anim_set_duration(&a, load_ >= 2 ? 500 : 1600);
            lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
            lv_anim_start(&a);
        }
        circle(pc, 46, 100, 3, load_ ? col::green : col::red);
        cv_.reset(new ClawdView(scene_, 6, 84, 62));
        if (load_ == 0) {
            cv_->set_emotion(Emotion::Sleep);
            cv_->set_pose(Pose::Sit);
            label_box(scene_, app.sys.bridge ? "Чекаю даних…" : "ПК не на зв'язку", F12, col::muted, 4, 10, 160);
        } else if (load_ == 1) {
            cv_->set_emotion(Emotion::Tired);  // dozing
            cv_->set_pose(Pose::Sit);
            label_box(scene_, utf8_ellipsize(app.pc.top, 20).c_str(), F12, col::muted, 4, 10, 160);
        } else {
            cv_->set_emotion(load_ == 3 ? Emotion::Worried : Emotion::Surprised);
            cv_->set_pose(Pose::Wave);  // fanning
            cv_->set_sweat(true);
            bubble(scene_, load_ == 3 ? "Гаряче!" : "Працює!", 4, 4, 110, load_ == 3 ? col::red : col::card,
                   load_ == 3 ? col::bg : col::ink, 30);
        }
    }

private:
    Card cpu_{}, gpu_{}, ram_{};
    lv_obj_t *scene_ = nullptr;
    std::unique_ptr<ClawdView> cv_;
    int load_ = -1;
};

}  // namespace

std::unique_ptr<Screen> make_games(App &a) { return std::unique_ptr<Screen>(new GamesScreen(a)); }
std::unique_ptr<Screen> make_oracle(App &a) { return std::unique_ptr<Screen>(new OracleScreen(a)); }
std::unique_ptr<Screen> make_photo(App &a) { return std::unique_ptr<Screen>(new PhotoScreen(a)); }
std::unique_ptr<Screen> make_music(App &a) { return std::unique_ptr<Screen>(new MusicScreen(a)); }
std::unique_ptr<Screen> make_pcmon(App &a) { return std::unique_ptr<Screen>(new PcScreen(a)); }

}  // namespace ui
