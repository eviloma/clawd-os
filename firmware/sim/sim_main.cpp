// Headless simulator: runs the real UI (src/ui) and core (src/core) on the PC,
// scripts touches and data, and writes PNG screenshots + a contact sheet.
//   pio run -e sim && .pio/build/sim/program build/sim
#include <lvgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>
#include "core/app.h"
#include "core/fmt.h"
#include "png.h"
#include "demo.h"
#include "sim.h"
#include "stress.h"
#include "ui_lint.h"
#include "ui/shell.h"

using namespace clawd;

static uint32_t g_ms = 0;
static int64_t g_base_utc = 0;
static uint16_t g_fb[320 * 240];
static int g_px = 0, g_py = 0;
static bool g_pressed = false;
static ui::Shell *g_shell = nullptr;
static App *g_app = nullptr;
static std::string g_out = "build/sim";
static std::vector<std::string> g_shots;
static int g_fail = 0;
static std::vector<std::vector<uint8_t>> g_frames;
static std::vector<std::pair<int, std::string>> g_mem;  // LVGL KB in use at each screenshot

static uint32_t tick_cb() { return g_ms; }

static void flush_cb(lv_display_t *d, const lv_area_t *, uint8_t *) { lv_display_flush_ready(d); }

static void read_cb(lv_indev_t *, lv_indev_data_t *data) {
    data->point.x = g_px;
    data->point.y = g_py;
    data->state = g_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (g_pressed && g_shell) g_shell->user_activity();
}

// Advance virtual time by `ms`, running LVGL and the app like the device loop.
static void step(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 5) {
        g_ms += 5;
        g_app->set_time(g_base_utc + g_ms / 1000, true);
        g_app->tick();
        g_shell->loop(g_ms);
        lv_timer_handler();
    }
}

static void tap(int x, int y, uint32_t hold = 80) {
    g_px = x;
    g_py = y;
    g_pressed = true;
    step(hold);
    g_pressed = false;
    step(150);
}

static void swipe(int x0, int x1, int y = 120) {
    g_px = x0;
    g_py = y;
    g_pressed = true;
    step(20);
    int steps = 8;
    for (int i = 1; i <= steps; i++) {
        g_px = x0 + (x1 - x0) * i / steps;
        step(10);
    }
    g_pressed = false;
    step(400);
}

// Finger drag from (x0, y0) to (x1, y1) in `ms` — strokes and vertical swipes.
static void drag(int x0, int y0, int x1, int y1, uint32_t ms = 240) {
    g_px = x0;
    g_py = y0;
    g_pressed = true;
    step(30);
    int steps = 12;
    for (int i = 1; i <= steps; i++) {
        g_px = x0 + (x1 - x0) * i / steps;
        g_py = y0 + (y1 - y0) * i / steps;
        step(ms / steps);
    }
    g_pressed = false;
    step(300);
}

static void shot(const char *name) {
    lv_refr_now(nullptr);
    std::vector<uint8_t> rgb(320 * 240 * 3);
    for (int i = 0; i < 320 * 240; i++) {
        uint16_t v = g_fb[i];
        uint8_t r = (v >> 11) & 0x1f, g = (v >> 5) & 0x3f, b = v & 0x1f;
        rgb[i * 3] = (r << 3) | (r >> 2);
        rgb[i * 3 + 1] = (g << 2) | (g >> 4);
        rgb[i * 3 + 2] = (b << 3) | (b >> 2);
    }
    std::string path = g_out + "/" + name + ".png";
    png::write(path.c_str(), rgb.data(), 320, 240);
    g_shots.push_back(name);
    g_frames.push_back(rgb);
    lint::run(name);
    lv_mem_monitor_t mm;
    lv_mem_monitor(&mm);
    g_mem.push_back({(int)((mm.total_size - mm.free_size) / 1024), name});
}

static void check(bool ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        g_fail++;
    } else {
        printf("ok:   %s\n", what);
    }
}

// Sheets of 4×3 screenshots (sheet-1.png, …) for quick review.
static void contact_sheet() {
    const int cols = 4, rows = 3, gap = 8, w = 320, h = 240;
    const int sw = cols * w + (cols + 1) * gap, sh = rows * h + (rows + 1) * gap;
    int n = 1;
    for (size_t first = 0; first < g_frames.size(); first += cols * rows, n++) {
        std::vector<uint8_t> img((size_t)sw * sh * 3, 0x55);
        for (int k = 0; k < cols * rows && first + k < g_frames.size(); k++) {
            int ox = gap + (k % cols) * (w + gap), oy = gap + (k / cols) * (h + gap);
            const auto &f = g_frames[first + k];
            for (int y = 0; y < h; y++) memcpy(&img[((size_t)(oy + y) * sw + ox) * 3], &f[(size_t)y * w * 3], w * 3);
        }
        std::string p = g_out + "/sheet-" + std::to_string(n) + ".png";
        png::write(p.c_str(), img.data(), sw, sh);
    }
    std::string p = g_out + "/index.txt";
    FILE *f = fopen(p.c_str(), "w");
    if (!f) return;
    for (size_t i = 0; i < g_shots.size(); i++) fprintf(f, "%d %s\n", (int)i + 1, g_shots[i].c_str());
    fclose(f);
}



// ---------------------------------------------------------------- monkey test
// Thousands of random taps, swipes, long presses, bridge messages and state
// flips. Crashes and LVGL asserts abort the process; memory must not creep.
static uint32_t mk_seed = 1;
static uint32_t mk_rand(uint32_t n) {
    mk_seed = mk_seed * 1103515245u + 12345u;
    return (mk_seed >> 8) % n;
}

static int monkey(App &app, ui::Shell &shell, int actions, uint32_t seed) {
    mk_seed = seed;
    std::string reply;
    int perm_n = 0, problems = 0;
    lv_mem_monitor_t mon;
    long baseline = -1;
    auto link = [&](const std::string &j) { app.on_link(j.c_str(), j.size(), true, reply); };
    ScreenId all[kScreenCount];
    for (int k = 0; k < kScreenCount; k++) all[k] = (ScreenId)k;
    size_t lint0 = lint::all().size();
    for (int i = 1; i <= actions; i++) {
        uint32_t r = mk_rand(100);
        char b[256];
        if (r < 50) {
            tap((int)mk_rand(320), (int)mk_rand(240), 40 + mk_rand(150));
        } else if (r < 62) {
            if (mk_rand(2)) swipe(280, 40, 40 + (int)mk_rand(160));
            else swipe(40, 280, 40 + (int)mk_rand(160));
        } else if (r < 66) {
            tap((int)mk_rand(320), (int)mk_rand(240), 600 + mk_rand(3000));  // long press / hold
        } else if (r < 80) {
            switch (mk_rand(12)) {
                case 0:
                    snprintf(b, sizeof b, R"({"t":"perm_request","id":"m%d","sid":"s1","project":"proj","tool":"Bash","summary":"cmd %d"})", ++perm_n, perm_n);
                    link(b);
                    break;
                case 1:
                    snprintf(b, sizeof b, R"({"t":"perm_cancel","id":"m%d"})", (int)mk_rand(perm_n + 1));
                    link(b);
                    break;
                case 2: {
                    static const char *const st[] = {"working", "idle", "waiting", "ended"};
                    snprintf(b, sizeof b, R"({"t":"session","sid":"s%d","project":"p","state":"%s","activity":"роблю щось"})",
                             (int)mk_rand(3), st[mk_rand(4)]);
                    link(b);
                    break;
                }
                case 3: link(R"({"t":"event","kind":"done","project":"p","text":"готово"})"); break;
                case 4:
                    snprintf(b, sizeof b, R"({"t":"limits","five_hour":{"pct":%d,"resets_at":%lld},"seven_day":{"pct":%d,"resets_at":%lld}})",
                             (int)mk_rand(101), (long long)app.now + 3600, (int)mk_rand(101), (long long)app.now + 86400);
                    link(b);
                    break;
                case 5:
                    snprintf(b, sizeof b, R"({"t":"tasks","sid":"s1","items":[{"id":"1","title":"a","status":"%s"},{"id":"2","title":"b","status":"pending"}]})",
                             mk_rand(2) ? "completed" : "in_progress");
                    link(b);
                    break;
                case 6: link(mk_rand(2) ? R"({"t":"mode","sid":"s1","mode":"plan"})" : R"({"t":"mode","sid":"s1","mode":"normal"})"); break;
                case 7:
                    snprintf(b, sizeof b, R"({"t":"limits","five_hour":{"pct":%d,"resets_at":%lld}})", (int)mk_rand(101),
                             (long long)(app.now + 3600));
                    link(b);
                    break;
                case 8: link(R"({"t":"update_available","fw":"2.0.0","notes":"n"})"); break;
                case 9: link(R"({"t":"pair_start"})"); break;
                case 10:
                    snprintf(b, sizeof b, R"({"t":"stats","day":"x","tokens":%u})", (unsigned)(app.stats.today.tokens + mk_rand(50000)));
                    link(b);
                    break;
                default: link(R"({"t":"ping"})"); break;
            }
        } else if (r < 86) {
            shell.go(all[mk_rand(kScreenCount)]);
        } else if (r < 89) {
            shell.open_list();
        } else if (r < 93) {
            switch (mk_rand(7)) {
                case 0: app.on_link_state(!app.sys.bridge, false); break;
                case 1: app.sys.wifi = !app.sys.wifi; break;
                case 2: app.sys.night = !app.sys.night; break;
                case 3: app.focus_start(); break;
                case 4: app.salute_until = app.now + 5; break;
                case 5: app.toasts.push_back("тост"); break;
                default:
                    if (!app.cal.events.empty()) {
                        app.cal.events[0].start = app.now + 120;
                        app.cal.dismissed_uid.clear();
                    }
            }
            app.touch();
        } else if (r < 95) {
            g_base_utc += 600 + mk_rand(86400);  // time jumps
        } else {
            step(500 + mk_rand(4000));  // idle (timers, night mode)
        }
        step(30 + mk_rand(300));
        if (i % 37 == 0 && !shell.animating()) lint::run("monkey-state");  // whatever random state we are in
        if (i % 250 == 0) {
            // settle on Home with no overlays, then look at the memory in use
            app.perms.clear();
            app.salute_until = 0;
            app.sys.pair_code.clear();
            app.sys.update_offer = false;
            app.cal.dismissed_uid = app.cal.events.empty() ? "" : app.cal.events[0].uid;
            app.toasts.clear();
            app.sys.night = false;
            app.touch();
            shell.back_to_carousel();
            shell.go(ScreenId::Home);
            step(4000);
            lv_mem_monitor(&mon);
            long used = (long)(mon.total_size - mon.free_size);
            if (baseline < 0) baseline = used;
            printf("monkey %5d actions: LVGL in use %ld B (start %ld), peak %u B\n", i, used, baseline, (unsigned)mon.max_used);
            // a leak keeps memory up; a one-off overlay at the checkpoint does not
            static long last3[3] = {0, 0, 0};
            last3[(i / 250) % 3] = used;
            long low = last3[0] < last3[1] ? last3[0] : last3[1];
            if (last3[2] < low) low = last3[2];
            if (i / 250 >= 3 && low > baseline + 6000) {
                printf("FAIL: memory keeps growing (%ld B more than after the first round)\n", low - baseline);
                problems++;
            }
            lint::run("monkey-" + std::to_string(i));
        }
    }
    size_t lint_new = lint::all().size() - lint0;
    if (lint_new) {
        lint::print_summary();
        problems++;
    }
    printf("%s: %d random actions, %d problem(s)\n", problems ? "FAIL" : "ok", actions, problems);
    return problems ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc > 1) g_out = argv[1];
    // 2026-12-01 14:00 Kyiv (12:00 UTC), Tuesday
    g_base_utc = 1796126400;

    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *disp = lv_display_create(320, 240);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp, g_fb, nullptr, sizeof g_fb, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_indev_t *ind = lv_indev_create();
    lv_indev_set_type(ind, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(ind, read_cb);

    static App app;
    g_app = &app;
    uint32_t seed = 7;
    app.rand32 = [seed]() mutable {
        seed = seed * 1664525u + 1013904223u;
        return seed;
    };
    lv_rand_set_seed(42);
    std::vector<std::string> sent;
    app.send = [&](const std::string &s) { sent.push_back(s); };
    app.set_time(g_base_utc, true);
    demo_data(app, g_base_utc);

    static ui::Shell shell(app);
    g_shell = &shell;
    app.sys.bridge = false;   // the bridge connects a bit later
    shell.begin();
    for (int i = 2; i < argc; i++)
        if (!strcmp(argv[i], "--monkey")) {
            int n = i + 1 < argc ? atoi(argv[i + 1]) : 2000;
            uint32_t seed = i + 2 < argc ? (uint32_t)atoi(argv[i + 2]) : 1;
            step(3000);
            return monkey(app, shell, n, seed);
        }
    step(300);
    shot("21d-boot-checklist");
    app.sys.bridge = true;
    app.touch();
    step(2500);  // everything is ready → the checklist goes away

    // ---------------------------------------------------------------- carousel
    shot("01-home");
    swipe(260, 40);
    check(shell.current() == ScreenId::Limits, "swipe left opens Limits");
    shot("02-limits");
    swipe(260, 40);
    shot("04-clock");
    swipe(260, 40);
    shot("05-focus");
    swipe(260, 40);
    shot("10-todo");
    swipe(40, 260);
    check(shell.current() == ScreenId::Focus, "swipe right goes back");
    tap(300, 221);  // list button
    check(shell.in_list(), "list button opens the app list");
    shot("06-app-list");

    // every app via go()
    struct {
        ScreenId id;
        const char *name;
    } apps[] = {{ScreenId::Notify, "03-notify"},   {ScreenId::Calendar, "11-calendar"}, {ScreenId::Stats, "12-stats"},
                {ScreenId::Care, "13-care"},       {ScreenId::Games, "14-games"},       {ScreenId::Oracle, "15-oracle"},
                {ScreenId::Settings, "07-settings"},
                {ScreenId::Session, "23-session"}, {ScreenId::Project, "24-project"},  {ScreenId::Drinks, "25-drinks"},
                {ScreenId::Diary, "26-diary"},     {ScreenId::Rates, "27-rates"}};
    for (auto &a : apps) {
        shell.go(a.id);
        step(400);
        shot(a.name);
    }
    shell.back_to_carousel();
    shell.go(ScreenId::Home);
    step(300);

    // ---------------------------------------------------------------- home scenes
    app.sessions.push_back({"s1", "clawd-os", "Пишу тести…", SessionState::Working, app.now});
    app.touch();
    step(300);
    shot("01b-home-working");
    app.sessions.back().state = SessionState::Waiting;
    app.touch();
    step(300);
    shot("01c-home-waiting");
    app.sessions.clear();
    app.sys.bridge = false;
    app.touch();
    step(300);
    shot("21a-home-pc-offline");
    app.sys.wifi = false;
    app.touch();
    step(300);
    shot("21b-home-no-wifi");
    app.sys.wifi = true;
    app.sys.bridge = true;
    app.pet.sleeping = true;
    app.touch();
    step(300);
    shot("01d-home-night");
    app.pet.sleeping = false;
    app.touch();
    step(300);

    // ---------------------------------------------------------------- limits danger
    shell.go(ScreenId::Limits);
    app.limits.five_hour.pct = 92;
    app.limits.seven_day.pct = 84;
    app.touch();
    step(300);
    shot("02b-limits-danger");
    app.limits.five_hour.valid = app.limits.seven_day.valid = false;
    app.touch();
    step(300);
    shot("02c-limits-empty");
    app.limits.five_hour = {true, 37, g_base_utc + 3 * 3600};
    app.limits.seven_day = {true, 7, g_base_utc + 2 * 86400};

    // ---------------------------------------------------------------- overlays
    shell.go(ScreenId::Home);
    step(300);
    std::string reply;
    const char *perm = R"({"t":"perm_request","id":"p1","sid":"s1","project":"api-server","tool":"Bash","summary":"npm run migrate --force"})";
    app.on_link(perm, strlen(perm), true, reply);
    const char *perm2 = R"({"t":"perm_request","id":"p2","sid":"s1","project":"api-server","tool":"Edit","summary":"src/db.ts"})";
    app.on_link(perm2, strlen(perm2), true, reply);
    step(400);
    shot("03b-permission");
    tap(60, 212);  // "Так"
    check(!sent.empty() && sent.back().find("\"allow\"") != std::string::npos && sent.back().find("p1") != std::string::npos,
          "tapping Так sends perm_answer allow for p1");
    check(app.perms.size() == 1, "queue shows the next request");
    tap(260, 212);  // "Ні"
    check(sent.back().find("\"deny\"") != std::string::npos, "tapping Ні sends deny");
    step(300);

    app.cal.events[0].start = app.now + 240;
    app.touch();
    step(400);
    shot("11b-reminder");
    tap(90, 172);  // Ок
    check(app.reminder() == nullptr, "reminder Ок dismisses");

    app.salute_until = app.now + 60;
    app.touch();
    step(800);
    shot("19-new-year");
    tap(160, 120);
    check(app.salute_until == 0, "tap closes the salute");

    const char *ps = R"({"t":"pair_start"})";
    app.on_link(ps, strlen(ps), false, reply);
    step(300);
    shot("07b-pairing");
    app.close_pairing();
    app.sys.update_offer = true;
    app.sys.update_fw = "1.1.0";
    app.sys.update_notes = "Нові костюми і швидша карусель";
    app.touch();
    step(300);
    shot("07c-update");
    app.decline_update();
    step(300);

    app.toasts.push_back("Бейдж: Тиждень поспіль");
    step(400);
    shot("12b-toast");
    step(3000);

    // ---------------------------------------------------------------- night mode
    app.sys.night = true;
    app.touch();
    step(31000);
    shot("21c-night");
    tap(160, 120);
    app.sys.night = false;
    step(300);

    // ---------------------------------------------------------------- interactions
    shell.go(ScreenId::Todo);
    step(400);
    uint32_t xp0 = app.pet.xp;
    tap(160, 75);  // first row: "Купити ялинку"
    step(300);
    check(app.todos[0].done, "tap toggles a to-do");
    check(app.pet.xp > xp0, "a finished to-do gives XP");
    tap(140, 38);  // "Claude" tab
    step(300);
    shot("10b-todo-claude");

    shell.go(ScreenId::Care);
    step(400);
    unsigned ck = app.pet.cookies;
    app.pet.food = 40;
    tap(42, 185);  // Годувати
    step(300);
    check(app.pet.cookies == ck - 1, "feeding costs one cookie");
    shot("13b-care-fed");
    tap(251, 185);  // Речі
    step(300);
    shot("13c-wardrobe");
    tap(160, 218);  // Готово
    step(300);

    shell.go(ScreenId::Oracle);
    step(400);
    tap(80, 86);  // coin
    step(1200);
    shot("15b-oracle-coin");
    tap(148, 181);  // Назад
    step(300);
    tap(230, 86);  // die (D6)
    step(1200);
    shot("15c-oracle-die");
    tap(28, 165);  // D4
    step(1200);
    shot("15d-oracle-d4");
    tap(176, 165);  // D20
    step(1200);
    shot("15e-oracle-d20");
    tap(250, 165);  // D12 is not there: back to the list via Назад
    step(200);

    shell.go(ScreenId::Games);
    step(400);
    tap(51, 184);  // Лови баги
    step(1500);
    shot("14b-bugs");
    step(20000);  // nobody catches them → three bugs escape → game over
    shot("14c-game-over");
    check(app.stats.games_total >= 1, "a finished game is counted");
    tap(207, 209);  // Меню
    step(300);
    tap(143, 184);  // Стрибун
    step(600);
    tap(160, 120);
    step(150);
    shot("14d-jumper");
    step(15000);  // it will hit an obstacle sooner or later
    tap(207, 209);
    step(300);
    tap(235, 184);  // Пам'ять
    step(300);
    tap(57, 57);
    tap(127, 57);
    step(100);
    shot("14e-memory");
    step(1000);

    // ---------------------------------------------------------------- wave 2 (D-64…D-74)
    shell.go(ScreenId::Games);
    step(300);
    tap(277, 180);  // Хрестики
    step(300);
    tap(40, 56);  // the corner cell
    step(1000);   // Clawd thinks and answers
    shot("14f-tictactoe");
    for (int k = 0; k < 9; k++) {  // play on until the game ends
        tap(40 + (k % 3) * 56, 56 + (k / 3) * 56);
        step(900);
    }
    shot("14g-tictactoe-end");

    shell.go(ScreenId::Oracle);
    step(300);
    tap(80, 200);  // Куля (the third row peeks out)
    step(300);
    tap(104, 114, 1200);  // hold the ball
    step(200);
    shot("15f-oracle-ball");
    tap(65, 214);  // Назад
    step(300);
    tap(230, 200);  // Печиво
    step(300);
    shot("15g-oracle-cookie");
    tap(160, 110);  // crack it
    step(400);
    shot("15h-oracle-fortune");
    check(app.pet.fortune_day == app.local_day(), "the fortune cookie opens once a day");
    tap(65, 214);
    step(300);
    drag(160, 190, 160, 70);  // scroll the list
    step(300);
    shot("15i-oracle-list");
    tap(80, 148);  // Назви (the list is scrolled to the end)
    step(300);
    shot("15j-oracle-names");
    shell.go(ScreenId::Home);
    step(300);

    // Session: tap the sign → confirm → auto
    shell.go(ScreenId::Session);
    step(400);
    tap(78, 52);
    step(300);
    shot("23b-session-confirm");
    tap(91, 167);  // Увімкнути
    step(300);
    check(!sent.empty() && sent.back().find("set_mode") != std::string::npos && sent.back().find("auto") != std::string::npos,
          "the mode sign switches to auto only after a confirmation");
    app.session_stats.mode = ClaudeMode::Auto;
    app.touch();
    step(400);
    shot("23c-session-auto");
    app.session_stats.mode = ClaudeMode::Plan;
    app.touch();
    step(400);
    shot("23d-session-plan");

    shell.go(ScreenId::Project);
    step(400);
    tap(215, 108);  // the newest wagon
    step(300);
    shot("24b-project-commit");

    shell.go(ScreenId::Drinks);
    step(400);
    int water0 = app.drinks.count[0];
    tap(58, 110);
    step(200);
    check(app.drinks.count[0] == water0 + 1, "a tap on the glass adds one");
    tap(58, 110, 1000);
    step(200);
    check(app.drinks.count[0] == water0, "holding the glass takes one back");
    tap(70, 38);  // the drink name → picker
    step(300);
    shot("25b-drinks-picker");
    tap(160, 105);  // Чай
    step(300);

    shell.go(ScreenId::Diary);
    step(400);
    tap(183, 220);  // Наліпки
    step(400);
    shot("26b-diary-stickers");

    shell.go(ScreenId::Rates);
    step(400);
    tap(57, 178);  // USD plaque
    step(300);
    shot("27b-rates-usd");

    shell.go(ScreenId::Home);
    step(600);
    drag(130, 120, 190, 126, 600);  // stroke Clawd
    shot("21e-home-pet");
    step(2500);
    for (int k = 0; k < 5; k++) tap(150, 130, 40);
    step(300);
    shot("21f-home-spin");
    step(2500);

    shell.go(ScreenId::Home);
    step(300);

    // ---------------------------------------------------------------- edge cases for the UI lint
    {
        ScreenId all[kScreenCount];
        for (int k = 0; k < kScreenCount; k++) all[k] = (ScreenId)k;
        auto visit_all = [&](const char *prefix) {
            for (ScreenId id : all) {
                shell.go(id);
                step(400);
                char name[48];
                snprintf(name, sizeof name, "%s-%02d", prefix, (int)id);
                shot(name);
            }
            shell.open_list();
            step(300);
            shot((std::string(prefix) + "-list").c_str());
            shell.back_to_carousel();
            step(300);
        };
        size_t lint_before = lint::all().size();
        data_empty(app);
        step(300);
        visit_all("e");
        // Claude tab of the to-do list, empty
        shell.go(ScreenId::Todo);
        step(300);
        tap(140, 38);
        step(300);
        shot("e-todo-claude");
        data_extreme(app, app.now);
        step(300);
        visit_all("x");
        shell.go(ScreenId::Todo);
        step(300);
        tap(140, 38);
        step(300);
        shot("x-todo-claude");
        shell.go(ScreenId::Care);
        step(300);
        tap(251, 185);
        step(400);
        shot("x-wardrobe");
        tap(140, 22);  // "Кімната" tab
        step(300);
        shot("x-wardrobe-room");
        tap(160, 218);
        step(300);
        shell.go(ScreenId::Home);
        step(300);
        // overlays with long content
        std::string r2;
        const char *lp = R"({"t":"perm_request","id":"lp","project":"very-long-project-name-for-testing-layouts","tool":"Bash","summary":"docker compose -f docker-compose.production.yml run --rm migrate --force --verbose && npm run seed:all"})";
        app.on_link(lp, strlen(lp), true, r2);
        step(300);
        shot("x-ov-permission");
        app.perm_answer("lp", "deny");
        step(300);
        app.cal.events[0].start = app.now + 200;
        app.cal.dismissed_uid.clear();
        app.touch();
        step(300);
        shot("x-ov-reminder");
        app.reminder_ok();
        step(300);
        app.sys.update_offer = true;
        app.sys.update_fw = "12.34.567";
        app.sys.update_notes = "Нові костюми, швидша карусель, виправлення помилок і ще багато всього цікавого для Clawd";
        app.touch();
        step(300);
        shot("x-ov-update");
        app.decline_update();
        app.toasts.push_back("Ще ні: Місяць поспіль — 30 днів поспіль з Claude, і ще дуже довгий хвіст тексту");
        step(400);
        shot("x-ov-toast");
        step(4000);
        check(lint::all().size() == lint_before, "UI lint: no issues with empty and extreme data");
        demo_data(app, g_base_utc);
        app.sys.time_valid = true;
        app.touch();
        step(300);
    }

    // ---------------------------------------------------------------- first run
    app.settings.first_run_done = false;
    shell.restart();
    step(500);
    shot("08a-first-run");
    tap(238, 218);
    step(300);
    shot("08b-first-run-letter-ask");
    tap(238, 218);
    step(300);
    shot("08c-first-run-letter");
    tap(133, 218);  // Дякую!  (Wi-Fi is up in the demo → straight to clawd.local)
    step(300);
    shot("08d-first-run-qr");
    tap(238, 218);
    step(300);
    shot("08e-first-run-bridge");
    tap(253, 218);  // Готово
    step(600);
    check(app.settings.first_run_done, "first run finishes and is remembered");
    check(shell.current() == ScreenId::Home, "after the first run the carousel starts at Home");

    contact_sheet();
    lint::print_summary();
    std::sort(g_mem.rbegin(), g_mem.rend());
    printf("Heaviest screens (LVGL KB in use):");
    for (size_t i = 0; i < g_mem.size() && i < 6; i++) printf(" %s=%d", g_mem[i].second.c_str(), g_mem[i].first);
    printf("\n");
    check(lint::all().empty(), "UI lint: no issues on any screen");
    lv_mem_monitor_t mon;
    lv_mem_monitor(&mon);
    printf("LVGL memory: peak %u KB of %u KB, fragmentation %u%%\n", (unsigned)(mon.max_used / 1024),
           (unsigned)(mon.total_size / 1024), (unsigned)mon.frag_pct);
    check(mon.max_used < mon.total_size * 85 / 100, "LVGL peak memory stays below 85% of the 72 KB budget");
    printf("%d screenshots in %s, %d failed checks\n", (int)g_shots.size(), g_out.c_str(), g_fail);
    return g_fail ? 1 : 0;
}
