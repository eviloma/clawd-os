// Games (D-22, D-23) and randomizers (D-25). The photo frame (D-26) was removed
// in D-77, music (D-27) and the PC monitor (D-16) in D-76.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "clawd.h"
#include "core/extras.h"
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
    enum class Mode { Menu, Bugs, Jumper, Memory, Ttt, Over };

    bool swipe_ok() const override { return mode_ == Mode::Menu; }
    bool chrome() const override { return mode_ == Mode::Menu || mode_ == Mode::Over; }
    bool status_bar() const override { return mode_ == Mode::Menu || mode_ == Mode::Ttt; }

    void build(lv_obj_t *r) override {
        root = r;
        menu();
    }

    void clear() {
        cv_.reset();
        hint_ = nullptr;
        lv_obj_clean(root);
        bugs_.clear();
        obstacles_.clear();
        cards_.clear();
    }

    // ---------------------------------------------------------- menu
    void menu() {
        mode_ = Mode::Menu;
        app.touch();  // the shell re-reads chrome()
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
        // cookies won in games today (max 10, D-20), right-aligned under the window
        char b[32];
        snprintf(b, sizeof b, "%d/10", app.pet.game_cookies_today);
        lv_obj_t *pill = cookie_pill(root, 0, 96, 0);
        set_text(lv_obj_get_child(pill, 1), b);
        lv_obj_update_layout(pill);
        lv_obj_set_x(pill, W - 12 - lv_obj_get_width(pill));
        static const char *const names[] = {"Лови баги", "Стрибун", "Пам'ять", "Хрестики"};
        static const uint32_t cols[] = {col::green, col::clawd, col::accent, col::yellow};
        for (int i = 0; i < 4; i++) {
            lv_obj_t *bt = button(root, names[i], 6 + i * 78, 162, 74, 36, cols[i], col::bg, start_cb, this, F12);
            lv_obj_set_user_data(bt, (void *)(intptr_t)i);
        }
    }

    static void start_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s, i]() {
            if (i == 0) s->start_bugs();
            else if (i == 1) s->start_jumper();
            else if (i == 2) s->start_memory();
            else s->start_ttt();
        });
    }

    // ---------------------------------------------------------- Tic-tac-toe (D-72)
    // You play X (lilac), Clawd plays O (orange). Board left, Clawd's panel right.
    void start_ttt() {
        mode_ = Mode::Ttt;
        app.touch();  // the shell re-reads chrome()
        clear();
        for (auto &v : board_) v = 0;
        ttt_done_ = false;
        clawd_ms_ = 0;
        lv_obj_t *fld = box(root, 10, 26, 172, 172, col::card2, 12);
        for (int i = 0; i < 9; i++) {
            cells_[i] = box(fld, 4 + (i % 3) * 56, 4 + (i / 3) * 56, 52, 52, col::card, 8);
            lv_obj_add_flag(cells_[i], LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(cells_[i], (void *)(intptr_t)i);
            lv_obj_add_event_cb(cells_[i], cell_cb, LV_EVENT_CLICKED, this);
        }
        cv_.reset(new ClawdView(root, 222, 62, 56));
        cv_->set_emotion(Emotion::Happy);
        cv_->set_outfit(app.outfit());
        hint_ = bubble(root, "Твій хід!", 196, 26, 118, col::card, col::ink, 60);
        char b[48];
        snprintf(b, sizeof b, "Ти %d : %d Clawd", ttt_you_, ttt_clawd_);
        score_ = label_box(root, b, F14, col::ink, 190, 124, 124, LV_TEXT_ALIGN_CENTER);
        snprintf(b, sizeof b, "рівень: %s", ttt_hard_ ? "Хитрий" : "Легкий");
        lvl_btn_ = button(root, b, 192, 146, 120, 36, col::card, col::accent, level_cb, this, F12);
        snprintf(b, sizeof b, "печиво сьогодні %d/10", app.pet.game_cookies_today);
        label_box(root, b, F12, col::muted, 10, 206, 200);
        button(root, LV_SYMBOL_LEFT, 236, 202, 44, 36, col::card, col::muted, menu_cb, this, &lv_font_montserrat_14);
    }
    void ttt_mark(int i, int who) {
        board_[i] = (uint8_t)who;
        lv_obj_t *cl = cells_[i];
        lv_obj_remove_flag(cl, LV_OBJ_FLAG_CLICKABLE);
        if (who == 1) {  // X: two crossed bars
            for (int r : {450, -450}) {
                lv_obj_t *bar = box(cl, 23, 6, 6, 40, col::accent, 3);
                lv_obj_set_style_transform_pivot_x(bar, 3, 0);
                lv_obj_set_style_transform_pivot_y(bar, 20, 0);
                lv_obj_set_style_transform_rotation(bar, r, 0);
            }
        } else {  // O: a ring
            lv_obj_t *o = box(cl, 9, 9, 34, 34, 0, LV_RADIUS_CIRCLE, LV_OPA_TRANSP);
            lv_obj_set_style_border_width(o, 6, 0);
            lv_obj_set_style_border_color(o, c(col::clawd), 0);
        }
    }
    static void cell_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        if (s->mode_ != Mode::Ttt || s->ttt_done_ || s->clawd_ms_ || s->board_[i]) return;
        s->ttt_mark(i, 1);
        if (!s->ttt_check()) {
            s->clawd_ms_ = 600;  // Clawd "thinks"
            bubble_set(s->hint_, "Хм, а якщо сюди…");
            if (s->cv_) s->cv_->set_emotion(Emotion::Surprised);
        }
    }
    void frame_ttt(uint32_t dt) {
        if (!clawd_ms_) return;
        if (clawd_ms_ > dt) {
            clawd_ms_ -= dt;
            return;
        }
        clawd_ms_ = 0;
        int m = ttt_move(board_, ttt_hard_, lv_rand(0, 0x7fffffff));
        if (m >= 0) ttt_mark(m, 2);
        if (!ttt_check()) {
            bubble_set(hint_, "Твій хід!");
            if (cv_) cv_->set_emotion(Emotion::Happy);
        }
    }
    // true when the game has ended (the result is shown)
    bool ttt_check() {
        int r = ttt_result(board_);
        if (!r) return false;
        ttt_done_ = true;
        int before = app.pet.cookies;
        app.ttt_finished(r, ttt_hard_);
        int got = (int)app.pet.cookies - before;
        if (r == 1) ttt_you_++;
        if (r == 2) ttt_clawd_++;
        for (auto *cl : cells_) lv_obj_remove_flag(cl, LV_OBJ_FLAG_CLICKABLE);
        char b[64];
        const char *head = r == 1 ? "Ех, переміг!" : r == 2 ? "Я виграв!" : "Нічия!";
        if (got > 0) snprintf(b, sizeof b, "%s +%d %s", head, got, plural(got, "печиво", "печива", "печив"));
        else snprintf(b, sizeof b, "%s", head);
        bubble_set(hint_, b);
        if (cv_) {
            cv_->set_emotion(r == 1 ? Emotion::Surprised : Emotion::Happy);
            cv_->set_pose(r == 2 ? Pose::Jump : Pose::Stand);
        }
        snprintf(b, sizeof b, "Ти %d : %d Clawd", ttt_you_, ttt_clawd_);
        set_text(score_, b);
        lv_obj_add_flag(lvl_btn_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_t *again = button(root, "Ще раз", 192, 146, 120, 36, col::clawd, col::bg, ttt_again_cb, this, F14);
        (void)again;
        return true;
    }
    static void ttt_again_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        s->later([s]() { s->start_ttt(); });
    }
    static void level_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        s->ttt_hard_ = !s->ttt_hard_;
        s->later([s]() { s->start_ttt(); });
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
        bool red;
    };
    void start_bugs() {
        mode_ = Mode::Bugs;
        app.touch();  // the shell re-reads chrome()
        clear();
        hud("Лови баги");
        // the laptop screen with some "code" on it — the bugs crawl in it
        lv_obj_t *lid = box(root, 10, 22, 300, 176, col::surface2, 10);
        field_ = box(lid, 6, 6, 288, 164, col::crust, 6);
        lv_obj_set_style_clip_corner(field_, true, 0);
        lv_obj_add_flag(field_, LV_OBJ_FLAG_CLICKABLE);  // missed taps land here
        static const uint32_t syn[] = {col::accent, col::blue, col::green, col::peach, col::muted, col::yellow};
        for (int row = 0; row < 11; row++) {
            int x = 8 + (row % 4 == 0 ? 0 : row % 3 == 0 ? 24 : 12);
            for (int k = 0; k < 3; k++) {
                int w = 14 + (row * 7 + k * 13) % 34;
                if (x + w > 280) break;
                box(field_, x, 8 + row * 14, w, 5, syn[(row + k) % 6], 2, LV_OPA_40);
                x += w + 6;
            }
        }
        box(root, 0, 198, 320, 8, col::card2, 3);
        hint_ = box(field_, 34, 58, 220, 48, col::bg, 12, LV_OPA_90);
        label_box(hint_, "Тапай багів, поки не втекли!", F14, col::ink, 0, 6, 220, LV_TEXT_ALIGN_CENTER);
        label_box(hint_, "Червоні — 3 тапи, але дають +3", F12, col::red, 0, 26, 220, LV_TEXT_ALIGN_CENTER);
        hint_ms_ = 2500;
        score_v_ = 0;
        lives_ = 3;
        spawn_ms_ = 0;
        speed_ = 1.0f;
        bugs_caught_ = 0;
        update_hud();
    }
    void spawn_bug() {
        bool red = rnd(0, 4) == 0;
        uint32_t body = red ? col::red : col::green, legs = red ? 0xc0566f : 0x6fae6a;
        lv_obj_t *b = box(field_, rnd(10, 244), rnd(14, 120), 30, 24, body, 11);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(b, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
        lv_obj_set_ext_click_area(b, 10);
        for (int i = 0; i < 3; i++) {  // legs
            box(b, -5, 4 + i * 7, 6, 3, legs, 1);
            box(b, 29, 4 + i * 7, 6, 3, legs, 1);
        }
        box(b, 7, -5, 3, 6, legs, 1);  // antennae
        box(b, 20, -5, 3, 6, legs, 1);
        box(b, 7, 6, 5, 5, col::crust, 3);  // eyes
        box(b, 18, 6, 5, 5, col::crust, 3);
        if (red)  // three health pips
            for (int i = 0; i < 3; i++) box(b, 8 + i * 5, 16, 4, 4, col::white, 2);
        lv_obj_add_event_cb(b, bug_cb, LV_EVENT_PRESSED, this);
        bugs_.push_back({b, red ? 3 : 1, (uint32_t)(1900 / speed_), red});
    }
    static void bug_cb(lv_event_t *e) {
        auto *s = static_cast<GamesScreen *>(lv_event_get_user_data(e));
        lv_obj_t *o = (lv_obj_t *)lv_event_get_current_target(e);
        for (auto &b : s->bugs_)
            if (b.o == o && b.hp > 0) {
                b.hp--;
                if (b.hp == 0) {
                    s->score_v_ += b.red ? 3 : 1;
                    s->bugs_caught_++;
                    b.ttl = 0;
                    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
                } else {
                    // knock one health pip off (pips are the last children)
                    uint32_t n = lv_obj_get_child_count(o);
                    lv_obj_add_flag(lv_obj_get_child(o, n - 3 + b.hp), LV_OBJ_FLAG_HIDDEN);
                    b.ttl += 300;  // a moment to finish it off
                }
                s->update_hud();
            }
    }
    void frame_bugs(uint32_t dt) {
        if (hint_) {
            if (hint_ms_ > dt) {
                hint_ms_ -= dt;
                return;  // the game starts after the hint
            }
            lv_obj_delete(hint_);
            hint_ = nullptr;
        }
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
        app.touch();  // the shell re-reads chrome()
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
        app.touch();  // the shell re-reads chrome()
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
        app.touch();  // the shell re-reads chrome()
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
            case Mode::Ttt: frame_ttt(dt); break;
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
    uint32_t spawn_ms_ = 0, flip_back_ms_ = 0, pressed_ms_ = 0, hint_ms_ = 0;
    lv_obj_t *hint_ = nullptr;
    float speed_ = 1, py_ = 0, vy_ = 0, dist_ = 0, next_ob_ = 0;
    bool holding_ = false;
    // tic-tac-toe
    uint8_t board_[9] = {};
    lv_obj_t *cells_[9] = {}, *lvl_btn_ = nullptr;
    bool ttt_hard_ = false, ttt_done_ = false;
    int ttt_you_ = 0, ttt_clawd_ = 0;
    uint32_t clawd_ms_ = 0;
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
        result_ = face_ = nullptr;
        title(root, "Рандомайзери");
        // 7 tiles in two columns, the list scrolls (D-71)
        lv_obj_t *list = panel(root, 0, 48, W, 162);
        lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(list, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_scroll_dir(list, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_flex_flow(list, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_left(list, 12, 0);
        lv_obj_set_style_pad_row(list, 8, 0);
        lv_obj_set_style_pad_column(list, 8, 0);
        lv_obj_set_style_pad_bottom(list, 30, 0);
        lv_obj_add_flag(list, LV_OBJ_FLAG_GESTURE_BUBBLE);
        static const char *const names[] = {"Монетка", "Кубик", "Так чи ні", "Число", "Куля", "Печиво", "Назви"};
        static const uint32_t cols[] = {col::yellow, col::accent, col::green, col::blue, col::teal, col::peach, col::pink};
        bool cookie_ready = app.pet.fortune_day != app.local_day();
        for (int i = 0; i < 7; i++) {
            lv_obj_t *t = box(list, 0, 0, 142, 64, col::card, 16);
            lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_flag(t, LV_OBJ_FLAG_GESTURE_BUBBLE);
            lv_obj_set_style_bg_color(t, c(col::card2), LV_STATE_PRESSED);
            lv_obj_set_user_data(t, (void *)(intptr_t)i);
            lv_obj_add_event_cb(t, pick_cb, LV_EVENT_CLICKED, this);
            box(t, 10, 12, 10, 40, cols[i], 5);
            label(t, names[i], F16, i == 5 && cookie_ready ? col::peach : col::ink, 30, 12);
            char sub[40];
            if (i == 0) snprintf(sub, sizeof sub, "орел / решка");
            else if (i == 1) snprintf(sub, sizeof sub, "D4 – D20");
            else if (i == 2) snprintf(sub, sizeof sub, "відповідь Clawd");
            else if (i == 3) snprintf(sub, sizeof sub, "1–%d", max_);
            else if (i == 4) snprintf(sub, sizeof sub, "з характером");
            else if (i == 5) snprintf(sub, sizeof sub, cookie_ready ? "чекає на тебе" : "завтра нове");
            else snprintf(sub, sizeof sub, "змінні, коміти");
            label_box(t, sub, F12, col::muted, 30, 36, 108);
        }
        // Clawd in the corner of the menu (D-25)
        cv_.reset(new ClawdView(root, 248, 14, 38));
        cv_->set_emotion(Emotion::Happy);
        cv_->set_pose(Pose::Wave);
    }

    static void pick_cb(lv_event_t *e) {
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s, i]() {
            if (i == 4) s->ball();
            else if (i == 5) s->cookie();
            else if (i == 6) s->names();
            else s->roll(i);
        });
    }

    void back_button(int y = 196) { button(root, "Назад", 20, y, 90, 36, col::card, col::ink, back_cb, this, F14); }

    // ---------------------------------------------------------- Magic ball (D-71): hold to ask
    void ball() {
        kind_ = 4;
        cv_.reset();
        lv_obj_clean(root);
        spinning_ = 0;
        title(root, "Куля Clawd");
        face_ = circle(root, 104, 114, 66, col::crust);
        lv_obj_set_style_border_width(face_, 4, 0);
        lv_obj_set_style_border_color(face_, c(col::card2), 0);
        lv_obj_add_flag(face_, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(face_, ball_cb, LV_EVENT_ALL, this);
        lv_obj_t *win = circle(face_, 62, 62, 56, 0x1f2a4a);
        result_ = label_box(win, "Спитай і утримуй", F12, col::ink, 0, 0, 100, LV_TEXT_ALIGN_CENTER, true);
        lv_obj_center(result_);
        cv_.reset(new ClawdView(root, 222, 96, 70));
        cv_->set_emotion(Emotion::Normal);
        cv_->set_pose(Pose::Wave);
        label_box(root, "утримуй кулю — ще раз", F12, col::muted, 180, 50, 130, LV_TEXT_ALIGN_RIGHT, true);
        back_button(196);
    }
    static void ball_cb(lv_event_t *e) {
        // LV_EVENT_ALL also delivers DELETE after the Screen object is gone: filter first
        lv_event_code_t code = lv_event_get_code(e);
        if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_LONG_PRESSED &&
            code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST && code != LV_EVENT_CLICKED)
            return;
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        if (code == LV_EVENT_PRESSED) {
            lv_obj_set_style_border_color(s->face_, c(col::teal), 0);
            set_text(s->result_, "…");
            lv_obj_center(s->result_);
        } else if (code == LV_EVENT_LONG_PRESSED) {
            set_text(s->result_, magic_answer(rnd(0, magic_answer_count() - 1)));
            lv_obj_center(s->result_);
            if (s->cv_) s->cv_->set_emotion(Emotion::Happy);
        } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
            lv_obj_set_style_border_color(s->face_, c(col::card2), 0);
            if (!strcmp(lv_label_get_text(s->result_), "…")) {
                set_text(s->result_, "Довше тримай");
                lv_obj_center(s->result_);
            }
        }
    }

    // ---------------------------------------------------------- Fortune cookie (D-71): once a day
    void cookie() {
        kind_ = 5;
        cv_.reset();
        lv_obj_clean(root);
        spinning_ = 0;
        title(root, "Печиво дня");
        bool opened = app.pet.fortune_day == app.local_day();
        if (!opened) {
            lv_obj_t *ck = cookie_icon(root, 105, 56, 110);
            lv_obj_add_flag(ck, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(ck, crack_cb, LV_EVENT_CLICKED, this);
            label_box(root, "Тапни, щоб розламати", F14, col::muted, 0, 172, W, LV_TEXT_ALIGN_CENTER);
        } else {
            lv_obj_t *pp = box(root, 16, 56, 288, 100, col::paper, 6);
            // no rotation: a transformed layer this big does not fit LVGL memory
            label_box(pp, fortune_text(app.pet.fortune_idx), HAND, 0x4c3a2c, 14, 8, 260, LV_TEXT_ALIGN_LEFT, true);
            label_box(root, "Наступне печиво завтра", F12, col::muted, 120, 168, 188, LV_TEXT_ALIGN_RIGHT);
        }
        back_button(196);
    }
    static void crack_cb(lv_event_t *e) {
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        s->app.pet.fortune_day = s->app.local_day();
        s->app.pet.fortune_idx = (uint16_t)rnd(0, fortune_count() - 1);
        s->app.saved_changed();
        s->later([s]() { s->cookie(); });
    }

    // ---------------------------------------------------------- Name generator (D-71)
    void names() {
        kind_ = 6;
        cv_.reset();
        lv_obj_clean(root);
        spinning_ = 0;
        title(root, "Генератор назв");
        static const char *const tn[] = {"Змінна", "Коміт"};
        tabs(root, 12, 46, tn, 2, commit_ ? 1 : 0, tab_cb, this);
        name_ = gen_name(commit_, lv_rand(0, 0x7fffffff));
        lv_obj_t *card = box(root, 12, 86, 296, 58, col::card, 14);
        lv_obj_t *nm = label_box(card, name_.c_str(), commit_ ? F14 : F16, col::clawd, 10, 0, 276, LV_TEXT_ALIGN_LEFT, true);
        lv_obj_align(nm, LV_ALIGN_LEFT_MID, 10, 0);
        std::string more = "ще: ";
        for (int i = 0; i < 2; i++) more += (i ? " · " : "") + gen_name(false, lv_rand(0, 0x7fffffff));
        user_text(label_box(root, more.c_str(), F12, col::muted, 12, 150, 296));
        button(root, "Ще одну", 20, 196, 100, 36, col::clawd, col::bg, more_cb, this, F14);
        button(root, "Назад", 128, 196, 90, 36, col::card, col::ink, back_cb, this, F14);
    }
    static void tab_cb(lv_event_t *e) {
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        s->commit_ = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e)) == 1;
        s->later([s]() { s->names(); });
    }
    static void more_cb(lv_event_t *e) {
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        s->later([s]() { s->names(); });
    }
    std::string value(int kind) {
        switch (kind) {
            case 0: return rnd(0, 1) ? "Орел" : "Решка";
            case 1: return std::to_string(rnd(1, sides_));
            case 2: {
                static const char *const a[] = {"Так!", "Ні", "Так", "Скоріше ні", "Звісно!", "Не зараз"};
                return a[rnd(0, 5)];
            }
            default: return std::to_string(rnd(1, max_));
        }
    }

    // Outline polygon around (cx, cy); points live in a member array (lv_line keeps the pointer).
    lv_obj_t *polygon(lv_obj_t *p, lv_point_precise_t *pts, int n, int cx, int cy, int r, int rot_deg, uint32_t color) {
        for (int i = 0; i <= n; i++) {
            int32_t ang = (rot_deg + i * 360 / n + 360) % 360;
            pts[i].x = cx + r * lv_trigo_cos(ang) / LV_TRIGO_SIN_MAX;
            pts[i].y = cy + r * lv_trigo_sin(ang) / LV_TRIGO_SIN_MAX;
        }
        return line(p, pts, n + 1, 5, color);
    }

    // The die body for the current number of sides (D4, D6, D8, D12, D20).
    void draw_die() {
        lv_obj_clean(face_);
        const int cx = 50, cy = 50;
        switch (sides_) {
            case 4: polygon(face_, pts_, 3, cx, cy + 10, 52, 270, col::peach); break;
            case 8: polygon(face_, pts_, 4, cx, cy, 50, 270, col::blue); break;
            case 12: polygon(face_, pts_, 5, cx, cy + 2, 48, 270, col::green); break;
            case 20:
                polygon(face_, pts_, 6, cx, cy, 50, 270, col::accent);
                lv_obj_set_style_line_opa(polygon(face_, pts2_, 3, cx, cy + 6, 30, 270, col::accent), LV_OPA_40, 0);
                break;
            default: box(face_, 6, 6, 88, 88, col::white, 18); break;  // D6: pips are drawn in show()
        }
        result_ = label(face_, "", sides_ == 6 ? F12 : F30, sides_ == 6 ? col::white : col::ink, 0, 0);
        if (sides_ == 6) lv_obj_add_flag(result_, LV_OBJ_FLAG_HIDDEN);
    }

    void roll(int kind) {
        kind_ = kind;
        cv_.reset();
        lv_obj_clean(root);
        static const char *const names[] = {"Монетка", "Кубик", "Так чи ні", "Число"};
        title(root, names[kind]);
        if (kind == 0) {
            face_ = circle(root, 100, 96, 48, col::yellow);
            lv_obj_set_style_border_width(face_, 5, 0);
            lv_obj_set_style_border_color(face_, c(0xd9b45a), 0);
            result_ = label(face_, "", F20, col::brown);
        } else if (kind == 1) {
            face_ = panel(root, 50, 46, 100, 100);
            lv_obj_add_flag(face_, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
            draw_die();
            static const int kinds[] = {4, 6, 8, 12, 20};
            for (int i = 0; i < 5; i++) {
                char b[8];
                snprintf(b, sizeof b, "D%d", kinds[i]);
                bool on = kinds[i] == sides_;
                lv_obj_t *bt = button(root, b, 12 + i * 37, 150, 33, 30, on ? col::accent : col::card,
                                      on ? col::bg : col::ink, die_cb, this, F12);
                lv_obj_set_user_data(bt, (void *)(intptr_t)kinds[i]);
            }
        } else if (kind == 2) {
            face_ = box(root, 20, 60, 170, 70, col::card, 20);
            result_ = label(face_, "", F20, col::ink);
        } else {
            face_ = panel(root, 0, 56, 200, 70);
            result_ = label(face_, "", F54, col::ink);
            button(root, "1–10", 20, 130, 52, 30, max_ == 10 ? col::accent : col::card, max_ == 10 ? col::bg : col::ink,
                   max_cb, this, F12);
            button(root, "1–100", 78, 130, 60, 30, max_ == 100 ? col::accent : col::card,
                   max_ == 100 ? col::bg : col::ink, max_cb, this, F12);
        }
        cv_.reset(new ClawdView(root, 204, 70, 80));
        cv_->set_emotion(Emotion::Surprised);
        cv_->set_pose(Pose::HoldUp);
        spinning_ = 700;
        final_ = value(kind);
        int by = kind == 1 ? 188 : 172;
        button(root, "Ще", 20, by, 80, 32, col::clawd, col::bg, again_cb, this, F14);
        button(root, "Назад", 108, by, 80, 32, col::card, col::ink, back_cb, this, F14);
    }

    void show(const std::string &v) {
        if (!result_ || !face_) return;
        if (kind_ == 1 && sides_ == 6) {  // pips on the white square
            draw_die();
            set_text(result_, v);
            int n = atoi(v.c_str());
            static const int P[7][6][2] = {{}, {{1, 1}}, {{0, 0}, {2, 2}}, {{0, 0}, {1, 1}, {2, 2}},
                                           {{0, 0}, {2, 0}, {0, 2}, {2, 2}},
                                           {{0, 0}, {2, 0}, {1, 1}, {0, 2}, {2, 2}},
                                           {{0, 0}, {2, 0}, {0, 1}, {2, 1}, {0, 2}, {2, 2}}};
            for (int i = 0; i < n && n <= 6; i++) circle(face_, 24 + P[n][i][0] * 26, 24 + P[n][i][1] * 26, 8, col::bg);
            return;
        }
        set_text(result_, v);
        lv_obj_center(result_);  // centred inside the coin / card / die
        if (kind_ == 1 && sides_ == 4) lv_obj_align(result_, LV_ALIGN_CENTER, 0, 12);  // a triangle's centre sits lower
    }

    void frame(uint32_t dt) override {
        if (!spinning_) return;
        tick_ms_ += dt;
        if (tick_ms_ > 70) {
            tick_ms_ = 0;
            show(value(kind_));
        }
        if (spinning_ > dt) {
            spinning_ -= dt;
            return;
        }
        spinning_ = 0;
        show(final_);
        if ((kind_ == 1 && sides_ != 6) || kind_ >= 2) lv_obj_set_style_text_color(result_, c(col::clawd), 0);
        if (cv_) {
            cv_->set_emotion(Emotion::Happy);
            cv_->set_pose(Pose::Jump);
        }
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
    static void die_cb(lv_event_t *e) {
        auto *s = static_cast<OracleScreen *>(lv_event_get_user_data(e));
        s->sides_ = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s]() { s->roll(1); });
    }

private:
    std::unique_ptr<ClawdView> cv_;
    lv_obj_t *result_ = nullptr, *face_ = nullptr;
    lv_point_precise_t pts_[8] = {}, pts2_[8] = {};
    int kind_ = 0, max_ = 100, sides_ = 6;
    uint32_t spinning_ = 0, tick_ms_ = 0;
    std::string final_, name_;
    bool commit_ = false;
};

}  // namespace

std::unique_ptr<Screen> make_games(App &a) { return std::unique_ptr<Screen>(new GamesScreen(a)); }
std::unique_ptr<Screen> make_oracle(App &a) { return std::unique_ptr<Screen>(new OracleScreen(a)); }

}  // namespace ui
