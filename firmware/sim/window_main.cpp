// Interactive simulator window (D-50): the real UI in a 320×240 window
// scaled ×3, the mouse is the touch screen, keys fire events.
//   pio run -e sim_window && .pio/build/sim_window/program [--first-run] [--zoom 2]
#include <SDL2/SDL.h>
#include <lvgl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <string>
#ifdef _WIN32
#include <windows.h>
#endif
#include "core/app.h"
#include "demo.h"
#include "sim.h"
#include "ui/shell.h"

using namespace clawd;

static App app;
static ui::Shell *shell = nullptr;
static int perm_n = 0;

static void link(const std::string &json) {
    std::string reply;
    app.on_link(json.c_str(), json.size(), true, reply);
    if (!reply.empty()) printf("device -> %s\n", reply.c_str());
}

static void help() {
    printf(
        "\nClawd OS simulator — the mouse is your finger (click = tap, drag = swipe)\n"
        "  P  permission request        C  cancel it (answered in terminal)\n"
        "  W  Claude working            I  idle            Q  Claude asks (waiting)\n"
        "  E  event \"done\"              X  event \"error\"   L  limits +10%%\n"
        "  A  alarm rings               R  calendar reminder in 4 min\n"
        "  N  New Year salute           U  update offer    K  pairing code\n"
        "  B  PC bridge on/off          F  Wi-Fi on/off    Z  night on/off\n"
        "  S  Clawd sleeps/wakes        M  music play/pause/none\n"
        "  1  +500 XP and 20 cookies    0  restart (first run)\n"
        "  H  this help\n\n");
}

static int key_watch(void *, SDL_Event *ev) {
    if (ev->type != SDL_KEYDOWN || ev->key.repeat) return 0;
    char b[512];
    switch (ev->key.keysym.sym) {
        case SDLK_p:
            snprintf(b, sizeof b,
                     R"({"t":"perm_request","id":"p%d","sid":"s1","project":"clawd-os","tool":"Bash","summary":"npm run migrate #%d","can_always":true})",
                     ++perm_n, perm_n);
            link(b);
            break;
        case SDLK_c:
            snprintf(b, sizeof b, R"({"t":"perm_cancel","id":"p%d","reason":"answered_in_terminal"})", perm_n);
            link(b);
            break;
        case SDLK_w: link(R"({"t":"session","sid":"s1","project":"clawd-os","state":"working","activity":"Пишу тести…"})"); break;
        case SDLK_i: link(R"({"t":"session","sid":"s1","project":"clawd-os","state":"idle"})"); break;
        case SDLK_q: link(R"({"t":"session","sid":"s1","project":"clawd-os","state":"waiting"})"); break;
        case SDLK_e: link(R"({"t":"event","kind":"done","project":"clawd-os","text":"Готово: тести зелені"})"); break;
        case SDLK_x: link(R"({"t":"event","kind":"error","project":"website","text":"Збірка впала"})"); break;
        case SDLK_l: {
            float p = app.limits.five_hour.valid ? app.limits.five_hour.pct + 10 : 10;
            if (p > 100) p = 5;
            snprintf(b, sizeof b,
                     R"({"t":"limits","five_hour":{"pct":%.0f,"resets_at":%lld},"seven_day":{"pct":%.0f,"resets_at":%lld}})", p,
                     (long long)app.now + 9000, p / 2, (long long)app.now + 300000);
            link(b);
            break;
        }
        case SDLK_a: app.ringing_alarm = 1; app.touch(); break;
        case SDLK_r:
            if (!app.cal.events.empty()) {
                app.cal.events[0].start = app.now + 240;
                app.cal.events[0].end = app.now + 1800;
                app.cal.dismissed_uid.clear();
                app.touch();
            }
            break;
        case SDLK_n: app.salute_until = app.now + 60; app.touch(); break;
        case SDLK_u: link(R"({"t":"update_available","fw":"1.1.0","notes":"Нові костюми"})"); break;
        case SDLK_k: link(R"({"t":"pair_start"})"); break;
        case SDLK_b: app.on_link_state(!app.sys.bridge, false); break;
        case SDLK_f: app.sys.wifi = !app.sys.wifi; app.touch(); break;
        case SDLK_z: app.sys.night = !app.sys.night; app.touch(); break;
        case SDLK_s: app.eco.toggle_sleep(); app.touch(); break;
        case SDLK_m:
            app.media.state = app.media.state == MediaState::Playing ? MediaState::Paused
                              : app.media.state == MediaState::Paused ? MediaState::None
                                                                      : MediaState::Playing;
            app.media.at = app.now;
            app.touch();
            break;
        case SDLK_1: app.pet.xp += 500; app.pet.cookies += 20; app.touch(); break;
        case SDLK_0: app.settings.first_run_done = false; shell->restart(); break;
        case SDLK_h: help(); break;
        default: break;
    }
    return 0;
}

int main(int argc, char **argv) {
    SDL_SetMainReady();
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);  // Ukrainian text and dashes in the console
#endif
    bool first_run = false;
    int zoom = 3;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--first-run")) first_run = true;
        else if (!strcmp(argv[i], "--zoom") && i + 1 < argc) zoom = atoi(argv[++i]);
    }
    lv_init();
    lv_tick_set_cb([]() -> uint32_t { return SDL_GetTicks(); });
    lv_display_t *disp = lv_sdl_window_create(320, 240);
    lv_sdl_window_set_zoom(disp, zoom);
    lv_sdl_window_set_title(disp, "Clawd OS — H: help in the console");
    lv_indev_t *mouse = lv_sdl_mouse_create();
    (void)mouse;

    int64_t now = (int64_t)time(nullptr);
    app.rand32 = []() -> uint32_t { return (uint32_t)rand() ^ ((uint32_t)rand() << 15); };
    app.send = [](const std::string &s) { printf("device -> %s\n", s.c_str()); };
    app.set_time(now, true);
    demo_data(app, now);
    app.settings.first_run_done = !first_run;
    shell = new ui::Shell(app);
    shell->begin();
    SDL_AddEventWatch(key_watch, nullptr);
    help();

    uint32_t last_mouse_down = 0;
    for (;;) {
        app.set_time((int64_t)time(nullptr), true);
        app.tick();
        // the mouse is the finger: any press counts as user activity (night mode wake-up)
        uint32_t buttons = SDL_GetMouseState(nullptr, nullptr);
        if (buttons && SDL_GetTicks() - last_mouse_down > 100) {
            last_mouse_down = SDL_GetTicks();
            shell->user_activity();
        }
        shell->loop(SDL_GetTicks());
        uint32_t wait = lv_timer_handler();
        SDL_Delay(wait < 5 ? wait : 5);
    }
}
