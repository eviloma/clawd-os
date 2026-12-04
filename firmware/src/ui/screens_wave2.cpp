// Wave 2 apps: Session (D-64), Project (D-65), Drinks (D-66), Diary (D-67),
// Rates (D-68), PC remote (D-69).
#include <stdio.h>
#include <string.h>
#include "clawd.h"
#include "core/extras.h"
#include "core/fmt.h"
#include "room.h"
#include "screens.h"
#include "theme.h"
#include "widgets.h"

namespace ui {

using namespace clawd;

namespace {

lv_obj_t *sign_board(lv_obj_t *p, int x, int y, int w, int h) {
    lv_obj_t *s = box(p, x, y, w, h, col::paper, 10);
    return s;
}

const char *pr_state_name(const std::string &st) {
    if (st == "open") return "відкритий";
    if (st == "draft") return "чернетка";
    if (st == "merged") return "злитий";
    if (st == "closed") return "закритий";
    if (st == "approved") return "схвалено";
    if (st == "changes_requested") return "є зауваги";
    return "";
}

std::string ago(int64_t now, int64_t at) {
    int64_t d = now - at;
    if (d < 60) return "щойно";
    return duration_short(d) + " тому";
}

// ================================================================ Session (D-64)

class SessionScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override { root = r; }

    std::string key() const {
        const SessionStats &s = app.session_stats;
        char b[96];
        snprintf(b, sizeof b, "%d|%d|%llu|%d|%d|%d", (int)s.mode, confirm_, (unsigned long long)(s.tokens_in + s.tokens_out),
                 (int)s.day.size(), app.sys.bridge, (int)(app.now / 60));
        return b;
    }

    void update() override {
        std::string k = key();
        if (k == key_) return;
        key_ = k;
        rebuild();
    }

    void rebuild() {
        cv_.reset();
        lv_obj_clean(root);
        const SessionStats &s = app.session_stats;
        bool has = app.sys.bridge && s.mode != ClaudeMode::Unknown;
        RoomOpts o;
        o.floor_y = 160;
        o.lamp = false;
        o.decor = false;
        o.furniture = false;
        o.window = false;
        build_room(root, app, o);
        if (!has) {
            cv_.reset(new ClawdView(root, 98, 50, 80));
            cv_->set_emotion(Emotion::Sleep);
            cv_->set_pose(Pose::Sit);
            label_box(root, "Claude Code відпочиває", F16, col::ink, 0, 150, W, LV_TEXT_ALIGN_CENTER);
            char b[96];
            snprintf(b, sizeof b, "Сьогодні: %u %s · %s токенів", (unsigned)app.stats.today.sessions,
                     plural(app.stats.today.sessions, "сесія", "сесії", "сесій"), big_number(app.stats.today.tokens).c_str());
            label_box(root, b, F12, col::muted, 0, 174, W, LV_TEXT_ALIGN_CENTER);
            return;
        }
        if (confirm_) {
            build_confirm();
            return;
        }
        // Clawd holding the mode sign (tap the sign to switch)
        lv_obj_t *sg = sign_board(root, 14, 26, 128, 52);
        label_box(sg, "РЕЖИМ", F12, col::brown, 0, 6, 128, LV_TEXT_ALIGN_CENTER);
        label_box(sg, mode_name(s.mode), F20, 0x4c3a2c, 0, 22, 128, LV_TEXT_ALIGN_CENTER);
        lv_obj_add_flag(sg, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(sg, 6);
        lv_obj_add_event_cb(sg, sign_cb, LV_EVENT_CLICKED, this);
        box(root, 32, 76, 4, 30, col::wood, 2);
        box(root, 112, 76, 4, 30, col::wood, 2);
        cv_.reset(new ClawdView(root, 30, 82, 70));
        cv_->set_pose(Pose::HoldUp);
        cv_->set_emotion(s.mode == ClaudeMode::Auto ? Emotion::Happy : Emotion::Normal);
        cv_->set_outfit(s.mode == ClaudeMode::Plan ? 9 : s.mode == ClaudeMode::Normal ? kCostumeHardHat : kCostumeRocket);
        // tokens of the session, "in coffee", and the jar of coins
        uint64_t tok = s.tokens_in + s.tokens_out;
        label_box(root, big_number(tok).c_str(), F20, col::ink, 150, 24, 160, LV_TEXT_ALIGN_RIGHT);
        char b[64];
        int cups = tokens_in_coffee(tok);
        snprintf(b, sizeof b, "токенів · ~%d %s", cups, plural(cups, "кава", "кави", "кав"));
        label_box(root, b, F12, col::muted, 150, 50, 160, LV_TEXT_ALIGN_RIGHT);
        lv_obj_t *jar = box(root, 252, 74, 48, 62, 0, 10, LV_OPA_TRANSP);
        lv_obj_set_style_border_width(jar, 3, 0);
        lv_obj_set_style_border_color(jar, c(col::muted), 0);
        int coins = (int)(tok / 150000);
        if (coins > 12) coins = 12;
        for (int i = 0; i < coins; i++) circle(jar, 10 + (i % 3) * 13, 50 - (i / 3) * 11, 5, col::yellow);
        if (s.mode == ClaudeMode::Auto) label_box(root, LV_SYMBOL_BULLET " правки без питань", F12, col::green, 150, 140, 160, LV_TEXT_ALIGN_RIGHT);
        // the day as a path on the floor: work / wait / pause from 8:00 till now
        int64_t day0 = from_local(app.local.year, app.local.mon, app.local.day, 8, 0, app.settings.tz);
        int64_t span = app.now - day0;
        if (span < 3600) span = 3600;
        lv_obj_t *track = box(root, 12, 166, 296, 10, col::card2, 5);
        lv_obj_set_style_clip_corner(track, true, 0);
        int64_t work = 0, wait = 0;
        for (auto &sg2 : s.day) {
            int64_t a = sg2.from < day0 ? day0 : sg2.from, z = sg2.to > app.now ? app.now : sg2.to;
            if (z <= a) continue;
            int x1 = (int)((a - day0) * 296 / span), x2 = (int)((z - day0) * 296 / span);
            if (x2 <= x1) x2 = x1 + 1;
            uint32_t colr = sg2.kind == 0 ? col::clawd : sg2.kind == 1 ? col::yellow : col::surface2;
            box(track, x1, 0, x2 - x1, 10, colr);
            (sg2.kind == 0 ? work : wait) += sg2.kind == 2 ? 0 : z - a;
        }
        snprintf(b, sizeof b, "працював %s · чекав %s", duration_short(work).c_str(), duration_short(wait).c_str());
        label_box(root, b, F12, col::muted, 12, 180, 268);
        label_box(root, "тап по табличці — інший режим", F12, col::card2, 12, 200, 260);
    }

    void build_confirm() {
        lv_obj_t *card = box(root, 12, 30, 296, 170, col::card, 16);
        label_box(card, "Увімкнути авто-прийняття правок?", F16, col::ink, 14, 12, 268, LV_TEXT_ALIGN_LEFT, true);
        label_box(card, "Claude змінюватиме файли без питань. Команди в терміналі все одно питатимуть дозволу.", F12,
                  col::muted, 14, 58, 268, LV_TEXT_ALIGN_LEFT, true);
        button(card, "Увімкнути", 14, 118, 130, 38, col::accent, col::bg, confirm_yes_cb, this, F14);
        button(card, "Скасувати", 152, 118, 130, 38, col::card2, col::ink, confirm_no_cb, this, F14);
    }

    static SessionScreen *self(lv_event_t *e) { return static_cast<SessionScreen *>(lv_event_get_user_data(e)); }
    static void sign_cb(lv_event_t *e) {
        auto *s = self(e);
        ClaudeMode next = next_mode(s->app.session_stats.mode);
        if (next == ClaudeMode::Auto) s->confirm_ = true;  // never switch to Auto without a confirmation
        else s->app.set_mode(next);
        s->key_.clear();
        s->later([s]() { s->update(); });
    }
    static void confirm_yes_cb(lv_event_t *e) {
        auto *s = self(e);
        s->confirm_ = false;
        s->app.set_mode(ClaudeMode::Auto);
        s->key_.clear();
        s->later([s]() { s->update(); });
    }
    static void confirm_no_cb(lv_event_t *e) {
        auto *s = self(e);
        s->confirm_ = false;
        s->key_.clear();
        s->later([s]() { s->update(); });
    }

private:
    std::unique_ptr<ClawdView> cv_;
    std::string key_;
    bool confirm_ = false;
};

// ================================================================ Project (D-65)

class ProjectScreen : public Screen {
public:
    using Screen::Screen;
    uint8_t topics() const override { return kTopicProject; }
    void build(lv_obj_t *r) override { root = r; }

    void update() override {
        const Project &p = app.project;
        char k[96];
        snprintf(k, sizeof k, "%d|%d|%d|%u|%u|%d|%lld|%d|%d", p.valid, (int)p.commits.size(), (int)p.ci, (unsigned)p.ahead,
                 (unsigned)p.dirty, sel_, (long long)p.at, app.sys.bridge, (int)(app.now / 600));
        if (k == key_) return;
        key_ = k;
        rebuild();
    }

    void header() {
        const Project &p = app.project;
        // branch icon: two dots and a line
        circle(root, 18, 32, 4, col::green);
        circle(root, 30, 40, 4, col::green);
        box(root, 17, 32, 2, 12, col::green);
        user_text(label_box(root, p.branch.c_str(), F16, col::ink, 40, 24, 170));
        uint32_t cc = p.ci == CiState::Passing ? col::green : p.ci == CiState::Failing ? col::red
                      : p.ci == CiState::Running ? col::yellow : col::card2;
        lv_obj_t *ci = box(root, 216, 24, 92, 24, cc, 12);
        char b[32];
        const char *sym = p.ci == CiState::Passing ? LV_SYMBOL_OK : p.ci == CiState::Failing ? LV_SYMBOL_CLOSE
                          : p.ci == CiState::Running ? LV_SYMBOL_REFRESH : LV_SYMBOL_MINUS;
        if (p.ci_total) snprintf(b, sizeof b, "CI %s %u/%u", sym, (unsigned)p.ci_passed, (unsigned)p.ci_total);
        else snprintf(b, sizeof b, "CI %s", sym);
        lv_obj_center(label(ci, b, F12, col::bg));
        if (p.pr_number) {
            snprintf(b, sizeof b, "PR #%d · %s", p.pr_number, pr_state_name(p.pr_state));
            label_box(root, b, F12, col::muted, 40, 44, 170);
        }
    }

    void rebuild() {
        cv_.reset();
        lv_obj_clean(root);
        const Project &p = app.project;
        if (!p.valid) {
            cv_.reset(new ClawdView(root, 98, 40, 80));
            cv_->set_emotion(Emotion::Normal);
            empty_state(root, 140, "Проєкту ще немає", app.sys.bridge ? "Відкрий Claude Code у git-репозиторії — тут з'явиться гілка, коміти і CI." : "ПК не на зв'язку.");
            return;
        }
        header();
        if (sel_ >= 0 && sel_ < (int)p.commits.size()) {
            detail(p.commits[sel_]);
            return;
        }
        // rails and sleepers
        for (int x = 8; x < 312; x += 16) box(root, x, 120, 6, 18, col::wood, 1);
        box(root, 0, 122, W, 3, col::muted);
        box(root, 0, 133, W, 3, col::muted);
        // locomotive with Clawd the driver (newest end, on the right)
        box(root, 238, 84, 72, 40, col::clawd, 8);
        box(root, 284, 70, 22, 20, col::clawd, 4);
        circle(root, 252, 126, 7, col::card2);
        circle(root, 292, 126, 7, col::card2);
        cv_.reset(new ClawdView(root, 244, 62, 28));
        cv_->set_emotion(p.ci == CiState::Failing ? Emotion::Worried : Emotion::Happy);
        // wagons = commits, newest next to the locomotive
        int n = (int)p.commits.size() < 5 ? (int)p.commits.size() : 5;
        for (int i = 0; i < n; i++) {
            int x = 238 - (i + 1) * 46;
            bool unpushed = i < (int)p.ahead;
            lv_obj_t *wg = box(root, x, 94, 42, 28, unpushed ? col::accent : col::card, 5);
            lv_obj_add_flag(wg, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_ext_click_area(wg, 4);
            lv_obj_set_user_data(wg, (void *)(intptr_t)i);
            lv_obj_add_event_cb(wg, wagon_cb, LV_EVENT_CLICKED, this);
            lv_obj_center(label(wg, p.commits[i].sha.substr(0, 4).c_str(), F12, unpushed ? col::bg : col::ink));
            circle(root, x + 10, 126, 4, col::card2);
            circle(root, x + 32, 126, 4, col::card2);
        }
        char b[64];
        if (p.ahead) {
            snprintf(b, sizeof b, LV_SYMBOL_UP "%u не запушено", (unsigned)p.ahead);
            label_box(root, b, F12, col::accent, 8, 72, 220, LV_TEXT_ALIGN_RIGHT);
        } else if (n) {
            label_box(root, "усе на origin", F12, col::muted, 8, 72, 220, LV_TEXT_ALIGN_RIGHT);
        }
        // the platform with cargo: uncommitted files
        box(root, 0, 150, W, 56, col::floor);
        if (p.dirty) {
            for (int i = 0; i < (p.dirty < 4 ? (int)p.dirty : 4); i++) box(root, 12 + i * 18, 160, 14, 14, col::wood, 2);
            snprintf(b, sizeof b, "%u %s чекають коміту", (unsigned)p.dirty, plural(p.dirty, "файл", "файли", "файлів"));
            label_box(root, b, F12, col::ink, 90, 160, 180);
        } else {
            label_box(root, "робоче дерево чисте", F12, col::muted, 12, 160, 200);
        }
        label_box(root, "тап по вагончику — коміт", F12, col::card2, 12, 184, 240);
    }

    void detail(const Commit &cm) {
        lv_obj_t *card = box(root, 10, 62, 300, 104, col::card, 14);
        char b[96];
        snprintf(b, sizeof b, "%s · %s · %s", cm.sha.c_str(), ago(app.now, cm.at).c_str(), cm.author.c_str());
        user_text(label_box(card, b, F12, col::muted, 12, 8, 276));
        lv_obj_t *m = user_text(label_box(card, cm.msg.c_str(), F14, col::ink, 12, 28, 276, LV_TEXT_ALIGN_LEFT, true));
        lv_obj_set_height(m, 2 * lv_font_get_line_height(F14));
        lv_label_set_long_mode(m, LV_LABEL_LONG_DOT);
        snprintf(b, sizeof b, "+%u −%u · %u %s", (unsigned)cm.add, (unsigned)cm.del, (unsigned)cm.files,
                 plural(cm.files, "файл", "файли", "файлів"));
        label(card, b, F12, col::green, 12, 80);
        int n = (int)app.project.commits.size();
        button(root, LV_SYMBOL_LEFT " Новіший", 10, 170, 96, 36, sel_ > 0 ? col::card : col::floor, col::ink, nav_cb, this, F12);
        button(root, "Колія", 112, 170, 70, 36, col::card2, col::ink, back_cb, this, F12);
        button(root, "Старіший " LV_SYMBOL_RIGHT, 188, 170, 92, 36, sel_ < n - 1 ? col::card : col::floor, col::ink, next_cb, this, F12);
    }

    static ProjectScreen *self(lv_event_t *e) { return static_cast<ProjectScreen *>(lv_event_get_user_data(e)); }
    static void wagon_cb(lv_event_t *e) {
        auto *s = self(e);
        s->sel_ = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s]() { s->update(); });
    }
    static void nav_cb(lv_event_t *e) {
        auto *s = self(e);
        if (s->sel_ > 0) s->sel_--;
        s->later([s]() { s->update(); });
    }
    static void next_cb(lv_event_t *e) {
        auto *s = self(e);
        if (s->sel_ < (int)s->app.project.commits.size() - 1) s->sel_++;
        s->later([s]() { s->update(); });
    }
    static void back_cb(lv_event_t *e) {
        auto *s = self(e);
        s->sel_ = -1;
        s->later([s]() { s->update(); });
    }

private:
    std::unique_ptr<ClawdView> cv_;
    std::string key_;
    int sel_ = -1;
};

// ================================================================ Drinks (D-66)

uint32_t drink_color(Drink d) {
    switch (d) {
        case Drink::Water: return col::blue;
        case Drink::Tea: return col::peach;
        case Drink::Coffee: return 0x8a6a4f;
        default: return 0xb4505b;
    }
}

class DrinksScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override { root = r; }

    void update() override {
        const Drinks &d = app.drinks;
        char k[64];
        snprintf(k, sizeof k, "%d%d%d%d|%d%d|%d|%d", d.count[0], d.count[1], d.count[2], d.count[3], d.left, d.right, picking_,
                 d.day);
        if (k == key_) return;
        key_ = k;
        rebuild();
    }

    void glass(int side) {
        const Drinks &d = app.drinks;
        Drink k = (Drink)(side ? d.right : d.left);
        int x = side ? 224 : 20;
        int cnt = d.count[(int)k], goal = d.goal[(int)k];
        bool over = drink_is_limit(k) && cnt > goal;
        // header: name ▾ (tap to choose)
        lv_obj_t *hd = button(root, "", x - 6, 24, 88, 28, col::bg, col::ink, pick_cb, this);
        lv_obj_set_ext_click_area(hd, 4);
        lv_obj_set_user_data(hd, (void *)(intptr_t)side);
        char b[40];
        snprintf(b, sizeof b, "%s " LV_SYMBOL_DOWN, drink_name(k));
        lv_obj_center(label(hd, b, F14, col::ink));
        // the glass
        lv_obj_t *g = box(root, x, 56, 76, 104, 0, 10, LV_OPA_TRANSP);
        lv_obj_set_style_border_width(g, 3, 0);
        lv_obj_set_style_border_color(g, c(over ? col::red : col::muted), 0);
        lv_obj_set_style_clip_corner(g, true, 0);
        int fill = goal ? cnt * 98 / goal : 0;
        if (fill > 98) fill = 98;
        if (fill) box(g, 0, 98 - fill, 70, fill, over ? col::red : drink_color(k), 0, LV_OPA_80);
        lv_obj_add_flag(g, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(g, (void *)(intptr_t)side);
        lv_obj_add_event_cb(g, glass_cb, LV_EVENT_ALL, this);
        snprintf(b, sizeof b, "%d / %d", cnt, goal);
        label_box(root, b, F20, over ? col::red : col::ink, x - 10, 164, 96, LV_TEXT_ALIGN_CENTER);
    }

    void rebuild() {
        cv_.reset();
        lv_obj_clean(root);
        if (picking_ >= 0) {
            build_picker();
            return;
        }
        glass(0);
        glass(1);
        cv_.reset(new ClawdView(root, 126, 106, 40));
        const char *cm = drinks_comment(app.drinks);
        bool worry = !strcmp(cm, "Може, водички?");
        cv_->set_emotion(worry ? Emotion::Worried : Emotion::Happy);
        cv_->set_bob(true);
        lv_obj_t *bb = bubble(root, cm, 0, 0, 116, worry ? col::yellow : col::card, worry ? col::bg : col::ink, 40);
        lv_obj_update_layout(bb);
        lv_obj_set_pos(bb, 160 - lv_obj_get_width(bb) / 2, 102 - lv_obj_get_height(bb));
        label_box(root, "тап по склянці +1 · утримання −1", F12, col::card2, 0, 196, 270, LV_TEXT_ALIGN_CENTER);
    }

    void build_picker() {
        const Drinks &d = app.drinks;
        int other = picking_ ? d.left : d.right;
        label(root, picking_ ? "Що рахувати праворуч?" : "Що рахувати ліворуч?", F16, col::ink, 12, 26);
        for (int i = 0; i < kDrinkCount; i++) {
            bool taken = i == other;
            lv_obj_t *row = box(root, 12, 48 + i * 38, 296, 36, taken ? col::floor : col::card, 10);
            circle(row, 18, 18, 7, drink_color((Drink)i));
            label(row, drink_name((Drink)i), F14, taken ? col::card2 : col::ink, 34, 9);
            char b[32];
            if (taken) snprintf(b, sizeof b, "уже %s", picking_ ? "ліворуч" : "праворуч");
            else snprintf(b, sizeof b, "%s %d", drink_is_limit((Drink)i) ? "ліміт" : "ціль", d.goal[i]);
            label_box(row, b, F12, col::muted, 150, 11, 136, LV_TEXT_ALIGN_RIGHT);
            if (!taken) {
                lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
                lv_obj_set_user_data(row, (void *)(intptr_t)i);
                lv_obj_add_event_cb(row, chosen_cb, LV_EVENT_CLICKED, this);
            }
        }
        label_box(root, "Ціль і ліміт змінюються на clawd.local", F12, col::muted, 12, 202, 260);
    }

    static DrinksScreen *self(lv_event_t *e) { return static_cast<DrinksScreen *>(lv_event_get_user_data(e)); }
    static void glass_cb(lv_event_t *e) {
        // LV_EVENT_ALL also delivers DELETE after the Screen object is gone: filter first
        lv_event_code_t code = lv_event_get_code(e);
        if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_LONG_PRESSED &&
            code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST && code != LV_EVENT_CLICKED)
            return;
        auto *s = self(e);
        int side = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        Drink k = (Drink)(side ? s->app.drinks.right : s->app.drinks.left);
        if (code == LV_EVENT_PRESSED) s->long_ = false;
        else if (code == LV_EVENT_LONG_PRESSED) {
            s->long_ = true;
            s->app.drink(k, -1);
        } else if (code == LV_EVENT_CLICKED && !s->long_) {
            s->app.drink(k, +1);
        }
    }
    static void pick_cb(lv_event_t *e) {
        auto *s = self(e);
        s->picking_ = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s]() { s->update(); });
    }
    static void chosen_cb(lv_event_t *e) {
        auto *s = self(e);
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        (s->picking_ ? s->app.drinks.right : s->app.drinks.left) = (uint8_t)i;
        s->picking_ = -1;
        s->app.saved_changed();
        s->later([s]() { s->update(); });
    }
    bool swipe_ok() const override { return picking_ < 0; }

private:
    std::unique_ptr<ClawdView> cv_;
    std::string key_;
    int picking_ = -1;
    bool long_ = false;
};

// ================================================================ Diary (D-67)

class DiaryScreen : public Screen {
public:
    using Screen::Screen;
    // the diary pages are flipped with its own buttons; the shell's swipe would leave the app
    void build(lv_obj_t *r) override { root = r; }

    int pages() const { return (int)app.stats.history.size() + 2; }  // history + today + collection

    void update() override {
        char k[48];
        snprintf(k, sizeof k, "%d|%u|%d|%d", page_, (unsigned)app.pet.badges, (int)app.stats.history.size(), app.local_day());
        if (k == key_) return;
        key_ = k;
        rebuild();
    }

    void rebuild() {
        lv_obj_clean(root);
        int n = pages();
        if (page_ < 0) page_ = n - 2;  // today
        if (page_ >= n) page_ = n - 1;
        if (page_ == n - 1) collection();
        else day_page(page_ == n - 2 ? app.stats.today : app.stats.history[page_]);
        // navigation
        int prev = page_ - 1;
        if (prev >= 0) {
            std::string t = std::string(LV_SYMBOL_LEFT " ") + short_date(prev == n - 2 ? app.stats.today.day : app.stats.history[prev].day);
            button(root, t.c_str(), 10, 202, 110, 36, col::card, col::ink, prev_cb, this, F12);
        }
        if (page_ < n - 1)
            button(root, page_ == n - 2 ? "Наліпки " LV_SYMBOL_RIGHT : "Далі " LV_SYMBOL_RIGHT, 128, 202, 110, 36, col::card,
                   col::ink, next_cb, this, F12);
    }

    std::string short_date(int32_t day) const {
        int y, m, d;
        civil_from_days(day, y, m, d);
        static const char *const mon[] = {"січ.", "лют.", "бер.", "квіт.", "трав.", "черв.",
                                          "лип.", "серп.", "вер.", "жовт.", "лист.", "груд."};
        return std::to_string(d) + " " + mon[(m - 1) % 12];
    }

    void day_page(const DayStats &ds) {
        lv_obj_t *pg = box(root, 8, 24, 304, 176, col::paper, 8);
        // ruled lines
        for (int y = 52; y < 170; y += 22) box(pg, 10, y, 284, 1, 0xe2c9a6);
        int y, m, d;
        int32_t day = ds.day ? ds.day : app.local_day();
        civil_from_days(day, y, m, d);
        DateTime dt = utc_to_dt(days_from_civil(y, m, d) * 86400);
        std::string head = kWeekdayLong[dt.wday];
        head[0] = head[0];
        char b[64];
        snprintf(b, sizeof b, "%s, %d %s", kWeekdayLong[dt.wday], d, kMonthGen[(m - 1) % 12]);
        label(pg, b, F14, col::brown, 12, 8);
        lv_obj_t *t = label_box(pg, diary_entry(ds, day).c_str(), HAND, 0x4c3a2c, 12, 30, 280, LV_TEXT_ALIGN_LEFT, true);
        lv_obj_set_height(t, 108);
        lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
        // stickers earned that day
        int sx = 12;
        for (auto &bd : badge_catalogue()) {
            if (!((app.pet.badges >> bd.id) & 1u) || app.pet.badge_day[bd.id] != day) continue;
            if (sx > 160) break;
            lv_obj_t *st = box(pg, sx, 142, 132, 26, col::clawd, 13);
            lv_obj_set_style_transform_rotation(st, sx % 2 ? -40 : 40, 0);
            label_box(st, bd.name, F12, col::bg, 4, 5, 124, LV_TEXT_ALIGN_CENTER);
            sx += 146;
        }
    }

    void collection() {
        int got = 0, total = (int)badge_catalogue().size();
        for (auto &bd : badge_catalogue()) got += (app.pet.badges >> bd.id) & 1u;
        char b[48];
        snprintf(b, sizeof b, "Мої наліпки · %d з %d", got, total);
        label(root, b, F16, col::ink, 12, 22);
        lv_obj_t *grid = panel(root, 8, 46, 304, 124);
        lv_obj_add_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(grid, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_scroll_dir(grid, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_row(grid, 6, 0);
        lv_obj_set_style_pad_column(grid, 6, 0);
        static const uint32_t cs[] = {col::clawd, col::accent, col::green, col::yellow, col::blue, col::pink, col::teal, col::peach};
        int i = 0;
        for (auto &bd : badge_catalogue()) {
            bool on = (app.pet.badges >> bd.id) & 1u;
            lv_obj_t *t = box(grid, 0, 0, 72, 38, on ? cs[i % 8] : col::card, 12);
            label_box(t, on ? bd.name : "?", F12, on ? col::bg : col::card2, 2, 3, 68, LV_TEXT_ALIGN_CENTER, true);
            lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(t, (void *)(intptr_t)bd.id);
            lv_obj_add_event_cb(t, sticker_cb, LV_EVENT_CLICKED, this);
            i++;
        }
        std::string hint = next_badge_hint(app.pet, app.stats);
        if (!hint.empty()) label_box(root, hint.c_str(), F12, col::muted, 12, 176, 296);
    }

    static DiaryScreen *self(lv_event_t *e) { return static_cast<DiaryScreen *>(lv_event_get_user_data(e)); }
    static void prev_cb(lv_event_t *e) {
        auto *s = self(e);
        s->page_--;
        s->later([s]() { s->update(); });
    }
    static void next_cb(lv_event_t *e) {
        auto *s = self(e);
        s->page_++;
        s->later([s]() { s->update(); });
    }
    static void sticker_cb(lv_event_t *e) {
        auto *s = self(e);
        int id = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        for (auto &bd : badge_catalogue())
            if (bd.id == id) {
                bool on = (s->app.pet.badges >> id) & 1u;
                s->app.toasts.push_back(std::string(on ? "" : "Ще ні: ") + bd.name + " — " + bd.hint);
            }
    }

private:
    std::string key_;
    int page_ = -1;
};

// ================================================================ Rates (D-68)

class RatesScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override { root = r; }

    void update() override {
        char k[48];
        snprintf(k, sizeof k, "%lld|%d|%d", (long long)app.rates.at, sel_, app.sys.wifi);
        if (k == key_) return;
        key_ = k;
        rebuild();
    }

    void rebuild() {
        cv_.reset();
        lv_obj_clean(root);
        RoomOpts o;
        o.floor_y = 150;
        o.lamp = false;
        o.decor = false;
        o.furniture = false;
        o.window = false;
        build_room(root, app, o);
        const Rate &r = app.rates.items[sel_];
        // the big screen on the wall with the week's chart
        lv_obj_t *scr = box(root, 10, 24, 212, 110, col::crust, 8);
        lv_obj_set_style_border_width(scr, 4, 0);
        lv_obj_set_style_border_color(scr, c(col::card2), 0);
        char b[48];
        snprintf(b, sizeof b, "%s · 7 днів", r.code.c_str());
        label(scr, b, F12, col::muted, 8, 4);
        if (r.valid) {
            float lo = r.week[0], hi = r.week[0];
            for (float v : r.week) {
                if (v < lo) lo = v;
                if (v > hi) hi = v;
            }
            if (hi - lo < 1e-6f) hi = lo + 1;
            for (int i = 0; i < 7; i++) {
                pts_[i].x = 10 + i * 30;
                pts_[i].y = 92 - (int)((r.week[i] - lo) * 64 / (hi - lo));
            }
            float ch = r.change_pct();
            lv_obj_t *ln = line(scr, pts_, 7, 3, ch >= 0 ? col::green : col::red);
            (void)ln;
            snprintf(b, sizeof b, "%+.1f%%", ch);
            for (char *p = b; *p; p++)
                if (*p == '.') *p = ',';
            label_box(scr, b, F12, ch >= 0 ? col::green : col::red, 120, 4, 76, LV_TEXT_ALIGN_RIGHT);
        } else {
            label_box(scr, app.sys.wifi ? "завантажую…" : "немає інтернету", F12, col::muted, 0, 44, 204, LV_TEXT_ALIGN_CENTER);
        }
        // Clawd the trader in a tie
        float ch = r.valid ? r.change_pct() : 0;
        cv_.reset(new ClawdView(root, 222, 66, 62));
        cv_->set_emotion(ch > 0.5f ? Emotion::Happy : ch < -0.5f ? Emotion::Worried : Emotion::Normal);
        cv_->set_pose(ch < -0.5f ? Pose::HoldUp : Pose::Stand);
        cv_->set_outfit(kCostumeTie);
        const char *say = !r.valid ? "Чекаю курсів" : ch > 3 ? "До місяця!" : ch > 0.5f ? "Росте!" : ch < -3 ? "Тримаймося!" : ch < -0.5f ? "Ой-ой…" : "Стабільно";
        bubble(root, say, 222, 26, 96, col::card, col::ink, 30);
        // three plaques: tap switches the chart
        for (int i = 0; i < 3; i++) {
            const Rate &x = app.rates.items[i];
            lv_obj_t *pl = box(root, 8 + i * 102, 156, 98, 44, i == sel_ ? col::card2 : col::card, 12);
            lv_obj_add_flag(pl, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(pl, (void *)(intptr_t)i);
            lv_obj_add_event_cb(pl, plaque_cb, LV_EVENT_CLICKED, this);
            label(pl, x.code.c_str(), F12, col::muted, 8, 4);
            std::string v = rate_text(x);
            if (x.valid && i < 2) v += " грн";
            label_box(pl, v.c_str(), F14, col::ink, 8, 20, 72);
            if (x.valid) {
                float c2 = x.change_pct();
                lv_obj_t *ar = label(pl, c2 >= 0 ? LV_SYMBOL_UP : LV_SYMBOL_DOWN, &lv_font_montserrat_14, c2 >= 0 ? col::green : col::red);
                lv_obj_align(ar, LV_ALIGN_TOP_RIGHT, -6, 4);
            }
        }
        if (app.rates.at && app.now - app.rates.at > 3 * 3600)
            label_box(root, ("станом на " + hhmm(to_local(app.rates.at, app.settings.tz))).c_str(), F12, col::muted, 12, 204, 200);
    }

    static void plaque_cb(lv_event_t *e) {
        auto *s = static_cast<RatesScreen *>(lv_event_get_user_data(e));
        s->sel_ = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s]() { s->update(); });
    }

private:
    std::unique_ptr<ClawdView> cv_;
    std::string key_;
    int sel_ = 2;
    lv_point_precise_t pts_[7] = {};
};

}  // namespace

std::unique_ptr<Screen> make_session(App &a) { return std::unique_ptr<Screen>(new SessionScreen(a)); }
std::unique_ptr<Screen> make_project(App &a) { return std::unique_ptr<Screen>(new ProjectScreen(a)); }
std::unique_ptr<Screen> make_drinks(App &a) { return std::unique_ptr<Screen>(new DrinksScreen(a)); }
std::unique_ptr<Screen> make_diary(App &a) { return std::unique_ptr<Screen>(new DiaryScreen(a)); }
std::unique_ptr<Screen> make_rates(App &a) { return std::unique_ptr<Screen>(new RatesScreen(a)); }

}  // namespace ui
