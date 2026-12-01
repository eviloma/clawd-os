// To-do (D-17), Claude stats & badges (D-19), Care & wardrobe (D-21).
#include <stdio.h>
#include "clawd.h"
#include "core/fmt.h"
#include "room.h"
#include "screens.h"
#include "shell.h"
#include "theme.h"
#include "widgets.h"

namespace ui {

using namespace clawd;

namespace {

lv_obj_t *scroll_list(lv_obj_t *p, int x, int y, int w, int h) {
    lv_obj_t *l = panel(p, x, y, w, h);
    lv_obj_add_flag(l, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);  // scrolling starts only on a clickable object
    lv_obj_set_scroll_dir(l, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(l, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(l, 5, 0);
    lv_obj_set_style_pad_bottom(l, 6, 0);
    return l;
}

lv_obj_t *checkbox(lv_obj_t *p, int x, int y, int state /*0 off, 1 done, 2 running*/) {
    lv_obj_t *cb = box(p, x, y, 22, 22, state == 1 ? col::green : col::bg, 7);
    if (state != 1) {
        lv_obj_set_style_border_width(cb, 2, 0);
        lv_obj_set_style_border_color(cb, c(state == 2 ? col::clawd : col::card2), 0);
    }
    if (state == 1) {
        lv_obj_t *l = label(cb, LV_SYMBOL_OK, &lv_font_montserrat_14, col::bg);
        lv_obj_center(l);
    } else if (state == 2) {
        box(cb, 6, 6, 6, 6, col::clawd, 3);
    }
    return cb;
}

// ================================================================ To-do

class TodoScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override {
        root = r;
        content_ = panel(root, 0, 20, W, 186);
    }

    void update() override {
        char key[64];
        int done = 0, cdone = 0;
        for (auto &t : app.todos) done += t.done;
        for (auto &t : app.tasks.items) cdone += t.status == TaskStatus::Completed;
        snprintf(key, sizeof key, "%d|%d|%d|%d|%d|%lld", tab_, (int)app.todos.size(), done, (int)app.tasks.items.size(),
                 cdone, (long long)app.tasks.at);
        std::string k = key;
        for (auto &t : app.tasks.items) k += (char)('0' + (int)t.status);
        if (k == key_) return;
        key_ = k;
        lv_obj_clean(content_);
        char a[32], b[32];
        snprintf(a, sizeof a, "Мої · %d/%d", done, (int)app.todos.size());
        snprintf(b, sizeof b, "Claude · %d/%d", cdone, (int)app.tasks.items.size());
        const char *names[] = {a, b};
        tabs(content_, 10, 4, names, 2, tab_, tab_cb, this);
        if (tab_ == 0) mine(done);
        else claude();
    }

    void mine(int done) {
        if (app.todos.empty()) {
            empty_state(content_, 60, "Справ немає", "Додай справи на телефоні: clawd.local, вкладка «Дані».");
            return;
        }
        // progress of the day
        lv_obj_t *br = bar(content_, 226, 14, 84, 8, col::card2, col::green);
        bar_set(br, (int)(done * 1000 / app.todos.size()), col::green);
        lv_obj_t *list = scroll_list(content_, 10, 38, 300, 140);
        for (auto &t : app.todos) {
            lv_obj_t *row = box(list, 0, 0, 300, 34, col::card, 11);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_bg_color(row, c(col::card2), LV_STATE_PRESSED);
            lv_obj_set_user_data(row, (void *)(intptr_t)t.id);
            lv_obj_add_event_cb(row, toggle_cb, LV_EVENT_CLICKED, this);
            checkbox(row, 7, 6, t.done ? 1 : 0);
            lv_obj_t *l = user_text(label_box(row, t.title.c_str(), F14, t.done ? col::muted : col::ink, 38, 8, t.time.empty() ? 250 : 200));
            if (t.done) lv_obj_set_style_text_decor(l, LV_TEXT_DECOR_STRIKETHROUGH, 0);
            if (!t.time.empty()) label_box(row, t.time.c_str(), F12, col::accent, 236, 10, 56, LV_TEXT_ALIGN_RIGHT);
        }
    }

    void claude() {
        const Session *s = app.active_session();
        std::string proj = s ? s->project : "";
        if (!proj.empty()) label_box(content_, utf8_ellipsize(proj, 14).c_str(), F12, col::muted, 200, 10, 110, LV_TEXT_ALIGN_RIGHT);
        if (app.tasks.items.empty()) {
            empty_state(content_, 60, "Плану ще немає", "Коли Claude Code складе план задач, він з'явиться тут.");
            return;
        }
        lv_obj_t *list = scroll_list(content_, 10, 38, 300, 140);
        for (auto &t : app.tasks.items) {
            bool run = t.status == TaskStatus::InProgress, done = t.status == TaskStatus::Completed;
            lv_obj_t *row = box(list, 0, 0, 300, 30, col::card, 10);
            if (run) {  // outline, unlike a border, does not shift the row's content
                lv_obj_set_style_outline_width(row, 2, 0);
                lv_obj_set_style_outline_pad(row, -2, 0);
                lv_obj_set_style_outline_color(row, c(col::clawd), 0);
            }
            checkbox(row, 6, 4, done ? 1 : run ? 2 : 0);
            lv_obj_t *l = user_text(label_box(row, t.title.c_str(), F12, done ? col::muted : col::ink, 36, 7, run ? 200 : 250));
            if (done) lv_obj_set_style_text_decor(l, LV_TEXT_DECOR_STRIKETHROUGH, 0);
            if (run) label_box(row, "зараз", F12, col::clawd, 236, 7, 54, LV_TEXT_ALIGN_RIGHT);
        }
    }

    static void tab_cb(lv_event_t *e) {
        auto *s = static_cast<TodoScreen *>(lv_event_get_user_data(e));
        s->tab_ = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->key_.clear();
        s->later([s]() { s->update(); });
    }
    static void toggle_cb(lv_event_t *e) {
        auto *s = static_cast<TodoScreen *>(lv_event_get_user_data(e));
        s->app.todo_toggle((uint16_t)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e)));
    }

private:
    lv_obj_t *content_ = nullptr;
    std::string key_;
    int tab_ = 0;
};

// ================================================================ Stats

const char *badge_symbol(int id) {
    static const char *const s[] = {LV_SYMBOL_PLAY,  LV_SYMBOL_CHARGE, LV_SYMBOL_CHARGE, LV_SYMBOL_UPLOAD,
                                    LV_SYMBOL_UPLOAD, LV_SYMBOL_BELL,  LV_SYMBOL_BELL,   LV_SYMBOL_OK,
                                    LV_SYMBOL_WARNING, LV_SYMBOL_SHUFFLE, LV_SYMBOL_EYE_CLOSE, LV_SYMBOL_EYE_OPEN,
                                    LV_SYMBOL_IMAGE, LV_SYMBOL_HOME,  LV_SYMBOL_UP,     LV_SYMBOL_UP};
    return (id >= 0 && id < 16) ? s[id] : LV_SYMBOL_DUMMY;
}

class StatsScreen : public Screen {
public:
    using Screen::Screen;
    void build(lv_obj_t *r) override {
        root = r;
        content_ = panel(root, 0, 20, W, 190);
    }

    void update() override {
        char key[64];
        snprintf(key, sizeof key, "%u|%u|%u|%u", (unsigned)app.pet.xp, (unsigned)app.pet.badges,
                 (unsigned)app.stats.today.tokens, (unsigned)app.stats.streak);
        if (key == key_) return;
        key_ = key;
        lv_obj_clean(content_);
        int lvl = app.eco.level();
        lv_obj_t *mc = mini_clawd(content_, 12, 6, 44, 34, Emotion::Happy);
        lv_obj_t *lb = box(content_, 42, 30, 22, 16, col::accent, 8);
        char b[64];
        snprintf(b, sizeof b, "%d", lvl);
        lv_obj_center(label(lb, b, F12, col::bg));
        (void)mc;
        snprintf(b, sizeof b, "Рівень %d", lvl);
        label(content_, b, F16, col::ink, 72, 4);
        label(content_, level_title(lvl), F12, col::accent, 72, 24);
        uint32_t lo = xp_for_level(lvl), hi = xp_for_level(lvl + 1);
        lv_obj_t *xb = bar(content_, 72, 42, 236, 8, col::card2, col::accent);
        bar_set(xb, (int)((app.pet.xp - lo) * 1000 / (hi - lo)), col::accent);
        if (app.pet.xp >= hi) snprintf(b, sizeof b, "макс. рівень");
        else snprintf(b, sizeof b, "%s / %s XP", big_number(app.pet.xp).c_str(), big_number(hi).c_str());
        label_box(content_, b, F12, col::muted, 200, 22, 108, LV_TEXT_ALIGN_RIGHT);

        struct {
            const char *k;
            std::string v;
            uint32_t col;
        } cards[] = {
            {"серія", std::to_string(app.stats.streak) + " " + plural(app.stats.streak, "день", "дні", "днів"), col::clawd},
            {"сесій", std::to_string(app.stats.sessions_total), col::ink},
            {"токени", big_number(app.stats.tokens_total), col::ink},
            {"сьогодні", "+" + big_number(app.stats.today.xp) + " XP", col::green},
        };
        for (int i = 0; i < 4; i++) {
            lv_obj_t *cd = box(content_, 10 + i * 76, 60, 70, 44, col::card, 12);
            label(cd, cards[i].k, F12, col::muted, 8, 4);
            // values that do not fit in F14 drop to F12
            label_box(cd, cards[i].v.c_str(), fits(F14, cards[i].v.c_str(), 58) ? F14 : F12, cards[i].col, 8, 21, 58);
        }
        label(content_, "Досягнення", F12, col::muted, 12, 110);
        int got = 0;
        for (auto &bd : badge_catalogue()) got += (app.pet.badges >> bd.id) & 1u;
        snprintf(b, sizeof b, "%d з %d", got, (int)badge_catalogue().size());
        label_box(content_, b, F12, col::muted, 200, 110, 108, LV_TEXT_ALIGN_RIGHT);
        int i = 0;
        for (auto &bd : badge_catalogue()) {
            bool on = (app.pet.badges >> bd.id) & 1u;
            static const uint32_t cs[] = {col::clawd, col::accent, col::green, col::yellow, col::blue, col::pink, col::teal, col::peach};
            lv_obj_t *t = box(content_, 12 + (i % 8) * 34, 126 + (i / 8) * 31, 28, 28, on ? cs[i % 8] : col::card, 9);
            lv_obj_t *l = label(t, badge_symbol(bd.id), &lv_font_montserrat_14, on ? col::bg : col::card2);
            lv_obj_center(l);
            lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(t, (void *)(intptr_t)bd.id);
            lv_obj_set_ext_click_area(t, 4);
            lv_obj_add_event_cb(t, badge_cb, LV_EVENT_CLICKED, this);
            i++;
        }
    }

    static void badge_cb(lv_event_t *e) {
        auto *s = static_cast<StatsScreen *>(lv_event_get_user_data(e));
        int id = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        for (auto &bd : badge_catalogue())
            if (bd.id == id) {
                bool on = (s->app.pet.badges >> id) & 1u;
                s->app.toasts.push_back(std::string(on ? "" : "Ще ні: ") + bd.name + " — " + bd.hint);
            }
    }

private:
    lv_obj_t *content_ = nullptr;
    std::string key_;
};

// ================================================================ Care + wardrobe

class CareScreen : public Screen {
public:
    using Screen::Screen;
    bool status_bar() const override { return false; }

    void build(lv_obj_t *r) override {
        root = r;
        top_ = panel(root, 0, 0, W, 34);
        scene_ = panel(root, 0, 30, W, 140);
        actions_ = panel(root, 0, 170, W, 34);
        static const char *const names[] = {"Годувати", "Гратися", "Спати", "Речі"};
        static const uint32_t cols[] = {col::clawd, col::accent, col::card2, col::card};
        for (int i = 0; i < 4; i++) {
            lv_obj_t *b = button(actions_, names[i], 8 + i * 70, 0, 66, 30, cols[i], i < 2 ? col::bg : col::ink, act_cb,
                                 this, F12);
            lv_obj_set_user_data(b, (void *)(intptr_t)i);
        }
    }

    void update() override {
        if (wardrobe_) return;
        char key[64];
        snprintf(key, sizeof key, "%d|%d|%d|%u|%d|%d|%d|%u", (int)app.pet.food, (int)app.pet.mood, (int)app.pet.energy,
                 (unsigned)app.pet.cookies, (int)app.eco.emotion(), app.outfit(), app.pet.sleeping,
                 (unsigned)app.pet.room_items);
        if (key == key_) return;
        key_ = key;
        lv_obj_clean(top_);
        need_meter(top_, 8, 2, "Ситість", (int)app.pet.food, col::peach);
        need_meter(top_, 86, 2, "Настрій", (int)app.pet.mood, col::pink);
        need_meter(top_, 164, 2, "Енергія", (int)app.pet.energy, col::teal);
        lv_obj_t *pill = cookie_pill(top_, 0, 4, app.pet.cookies);
        lv_obj_update_layout(pill);
        lv_obj_set_x(pill, W - 6 - lv_obj_get_width(pill));
        cv_.reset();
        lv_obj_clean(scene_);
        RoomOpts o;
        o.floor_y = 104;
        o.win_x = 240;
        o.win_y = 6;
        o.win_w = 56;
        o.win_h = 46;
        o.lamp = false;
        o.decor = false;
        build_room(scene_, app, o);
        cv_.reset(new ClawdView(scene_, 98, 6, 90));
        Emotion e = app.eco.emotion();
        if (react_until_ > lv_tick_get()) e = Emotion::Happy;
        cv_->set_emotion(e);
        cv_->set_outfit(app.outfit());
        cv_->set_pose(app.pet.sleeping ? Pose::Sit : react_until_ > lv_tick_get() ? Pose::Jump : Pose::Stand);
        cv_->set_bob(!app.pet.sleeping);
        if (!say_.empty() && react_until_ > lv_tick_get()) bubble(scene_, say_.c_str(), 14, 8, 120, col::card, col::ink, 60);
        if (app.pet.sleeping) {
            lv_obj_t *b = lv_obj_get_child(actions_, 2);
            set_text(lv_obj_get_child(b, 0), "Будити");
        } else {
            set_text(lv_obj_get_child(lv_obj_get_child(actions_, 2), 0), "Спати");
        }
    }

    void frame(uint32_t) override {
        if (react_until_ && lv_tick_get() > react_until_) {
            react_until_ = 0;
            key_.clear();
        }
    }

    void react(const std::string &say) {
        say_ = say;
        react_until_ = lv_tick_get() + 2500;
        key_.clear();
        update();
    }

    static void act_cb(lv_event_t *e) {
        auto *s = static_cast<CareScreen *>(lv_event_get_user_data(e));
        int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        std::string why;
        switch (i) {
            case 0:
                if (s->app.eco.feed(&why)) s->react("Ням! Дякую!");
                else s->app.toasts.push_back(why);
                break;
            case 1:
                if (s->app.eco.play(&why)) s->react("Ура, граємо!");
                else s->app.toasts.push_back(why);
                break;
            case 2:
                s->app.eco.toggle_sleep();
                s->key_.clear();
                break;
            case 3:
                s->open_wardrobe();
                return;
        }
        s->app.saved_changed();
    }

    // ---- wardrobe ("Речі")
    void open_wardrobe() {
        // free the room scene underneath while the wardrobe is open (memory);
        // closing it clears key_, so update() rebuilds the scene
        cv_.reset();
        lv_obj_clean(scene_);
        lv_obj_clean(top_);
        wardrobe_ = panel(root, 0, 0, W, H);
        lv_obj_set_style_bg_color(wardrobe_, c(col::bg), 0);
        lv_obj_set_style_bg_opa(wardrobe_, LV_OPA_COVER, 0);
        lv_obj_add_flag(wardrobe_, LV_OBJ_FLAG_CLICKABLE);
        fill_wardrobe();
    }

    void fill_wardrobe() {
        lv_obj_clean(wardrobe_);
        static const char *const names[] = {"Костюми", "Кімната"};
        tabs(wardrobe_, 10, 8, names, 2, wtab_, wtab_cb, this);
        cookie_pill(wardrobe_, 250, 10, app.pet.cookies);
        lv_obj_t *grid = panel(wardrobe_, 8, 44, 304, 156);
        lv_obj_add_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(grid, LV_OBJ_FLAG_CLICKABLE);  // scrolling starts only on a clickable object
        lv_obj_set_scroll_dir(grid, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_row(grid, 6, 0);
        lv_obj_set_style_pad_column(grid, 6, 0);
        ItemKind kind = wtab_ == 0 ? ItemKind::Outfit : ItemKind::Room;
        int lvl = app.eco.level();
        for (auto &it : item_catalogue()) {
            if (it.kind != kind) continue;
            bool own = app.eco.owns(it.id);
            bool worn = kind == ItemKind::Outfit ? app.pet.outfit == it.id : ((app.pet.room_items >> it.id) & 1u);
            bool locked = !own && it.min_level > lvl;
            lv_obj_t *t = box(grid, 0, 0, 71, 84, col::card, 12);
            if (worn) {
                lv_obj_set_style_border_width(t, 2, 0);
                lv_obj_set_style_border_color(t, c(col::accent), 0);
            }
            if (locked || (!own && it.price == 0)) lv_obj_set_style_opa(t, LV_OPA_50, 0);
            item_icon(t, it.id, 17, 5);
            lv_obj_t *nm = label_box(t, it.name, F12, col::ink, 0, 33, 71, LV_TEXT_ALIGN_CENTER, true);
            lv_obj_set_height(nm, 30);  // up to two lines
            std::string tag;
            uint32_t tc = col::muted;
            if (worn) tag = kind == ItemKind::Outfit ? "вдягнено" : "стоїть", tc = col::accent;
            else if (own) tag = app.eco.is_new(it.id) ? "нове!" : "є", tc = app.eco.is_new(it.id) ? col::yellow : col::green;
            else if (it.price == 0) tag = "сезонна";
            else if (locked) tag = "рів. " + std::to_string(it.min_level);
            else tag = std::to_string(it.price) + " печ.", tc = col::yellow;
            label_box(t, tag.c_str(), F12, tc, 2, 64, 67, LV_TEXT_ALIGN_CENTER);
            lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(t, (void *)(intptr_t)it.id);
            lv_obj_add_event_cb(t, item_cb, LV_EVENT_CLICKED, this);
        }
        button(wardrobe_, "Готово", 120, 204, 80, 28, col::accent, col::bg, close_cb, this, F12);
    }

    static void wtab_cb(lv_event_t *e) {
        auto *s = static_cast<CareScreen *>(lv_event_get_user_data(e));
        s->wtab_ = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        s->later([s]() { s->fill_wardrobe(); });
    }
    static void item_cb(lv_event_t *e) {
        auto *s = static_cast<CareScreen *>(lv_event_get_user_data(e));
        int id = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
        std::string why;
        if (s->app.eco.owns(id)) {
            s->app.eco.equip(id);
        } else if (s->app.eco.buy(id, &why)) {
            s->app.eco.equip(id);
            s->app.toasts.push_back(std::string("Куплено: ") + find_item(id)->name);
        } else {
            s->app.toasts.push_back(why);
        }
        s->app.saved_changed();
        s->later([s]() {
            if (s->wardrobe_) s->fill_wardrobe();
        });
    }
    static void close_cb(lv_event_t *e) {
        auto *s = static_cast<CareScreen *>(lv_event_get_user_data(e));
        lv_obj_delete_async(s->wardrobe_);
        s->wardrobe_ = nullptr;
        s->key_.clear();
    }
    bool swipe_ok() const override { return wardrobe_ == nullptr; }

private:
    lv_obj_t *top_ = nullptr, *scene_ = nullptr, *actions_ = nullptr, *wardrobe_ = nullptr;
    std::unique_ptr<ClawdView> cv_;
    std::string key_, say_;
    uint32_t react_until_ = 0;
    int wtab_ = 0;
};

}  // namespace

std::unique_ptr<Screen> make_todo(App &a) { return std::unique_ptr<Screen>(new TodoScreen(a)); }
std::unique_ptr<Screen> make_stats(App &a) { return std::unique_ptr<Screen>(new StatsScreen(a)); }
std::unique_ptr<Screen> make_care(App &a) { return std::unique_ptr<Screen>(new CareScreen(a)); }

}  // namespace ui
