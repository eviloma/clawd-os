// Clawd OS — device entry point (ESP32-2432S028R).
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <freertos/semphr.h>
#include <lvgl.h>
#include <sys/time.h>
#include <memory>
#include "core/app.h"
#include "hal/esp32/display.h"
#include "hal/esp32/storage.h"
#include "hal/hal.h"
#include "net/net.h"
#include "ui/shell.h"

#ifndef CLAWD_FW_VERSION
#define CLAWD_FW_VERSION "1.0.0"
#endif

namespace hal {
bool take_save_request();
}  // namespace hal

static SemaphoreHandle_t g_lock;
void clawd_lock() { xSemaphoreTakeRecursive(g_lock, portMAX_DELAY); }
void clawd_unlock() { xSemaphoreGiveRecursive(g_lock); }

// loop() runs LVGL; with its renderer at -O2 the default 8 KB left only ~1.6 KB (measured)
SET_LOOP_TASK_STACK_SIZE(10 * 1024);

static clawd::App app;
static ui::Shell *shell = nullptr;
static volatile bool g_calibrate = false;
void request_touch_calibration() { g_calibrate = true; }

static uint32_t last_save_ms = 0, dark_since = 0;
static bool ota_confirmed = false;
static volatile bool g_wake = false;      // a cue asked to wake the screen
static uint32_t wake_until_ms = 0;        // backlight stays up until then at night

// ---- cues (D-63: no speaker — the screen wakes up and the LED tells the rest).
// May run on the network task, so it only raises a flag for the main loop.
static void effect(clawd::Effect e) {
    if (app.settings.dnd) return;
    switch (e) {
        case clawd::Effect::Perm:
        case clawd::Effect::Reminder:
        case clawd::Effect::FocusEnd:
        case clawd::Effect::BreakEnd:
        case clawd::Effect::NewYear: g_wake = true; break;
        default: break;
    }
}

static void update_led(uint32_t ms) {
    uint8_t r = 0, g = 0, b = 0;
    float pulse = 0.5f + 0.5f * sinf(ms / 300.0f);
    if (!app.perms.empty()) {  // waiting for permission: yellow pulse (design-spec rule 2)
        r = (uint8_t)(120 * pulse + 20);
        g = (uint8_t)(90 * pulse + 15);
    } else if (app.salute_until > app.now) {  // New Year: rainbow
        uint8_t h = (ms / 8) & 0xff;
        r = h < 85 ? 255 - h * 3 : h < 170 ? 0 : (h - 170) * 3;
        g = h < 85 ? h * 3 : h < 170 ? 255 - (h - 85) * 3 : 0;
        b = h < 85 ? 0 : h < 170 ? (h - 85) * 3 : 255 - (h - 170) * 3;
        r /= 3, g /= 3, b /= 3;
    } else if (app.reminder()) {
        r = 90, g = 70;
    } else if (app.pomo.phase == clawd::FocusPhase::Focus && !app.pomo.paused) {
        r = 30, g = 8;  // dim orange
    } else if (app.pomo.phase == clawd::FocusPhase::ShortBreak || app.pomo.phase == clawd::FocusPhase::LongBreak) {
        g = 25, b = 22;  // teal
    }
    if (app.sys.night) r /= 4, g /= 4, b /= 4;
    static uint32_t last = 0xffffffff;
    uint32_t v = (r << 16) | (g << 8) | b;
    if (v != last) {
        last = v;
        hal::led(r, g, b);
    }
}

static void apply_settings() {
    if (!app.sys.night) hal::set_backlight(app.settings.brightness);
}

static void update_night(uint32_t ms) {
    bool night = false;
    if (app.settings.auto_night) {
        uint8_t lvl = hal::light_level();
        if (lvl < 6) {
            if (!dark_since) dark_since = ms;
        } else {
            dark_since = 0;
        }
        bool dark = dark_since && ms - dark_since > 60000;
        // The light sensor alone may only start night mode in the evening / at
        // night: a mis-read (or inverted) sensor must never dim the screen by day.
        bool evening = !app.sys.time_valid || app.local.hour >= 19 || app.local.hour < 9;
        night = (dark && evening) || (app.sys.time_valid && clawd::is_night_by_schedule(app.local, app.settings));
        if (!app.settings.first_run_done) night = false;  // never during the gift unboxing
    }
    if (night != app.sys.night) {
        app.sys.night = night;
        app.touch();
    }
    // backlight: dim at night unless the user just touched the screen
    static int last_bl = -1;
    bool awake = display::touched_recently(30000) || (int32_t)(wake_until_ms - ms) > 0;
    int bl = night && !awake ? 3 : app.settings.brightness;
    if (bl != last_bl) {
        last_bl = bl;
        hal::set_backlight(bl);
    }
}

static void save_state() {
    std::string js;
    {
        ClawdGuard g;
        js = app.save_json();
    }
    storage::save_state(js);
}

// ---- on-device self-test ("#selftest" on the USB serial, driven by tools/device-test.py).
// Prints "# st ok|FAIL|info <what>: <detail>" lines and "# st done <failures>".
// Read-only for the user's data: opens every screen, measures memory and frame
// time, checks storage, Wi-Fi, time and the fetched data; blinks the LED.
namespace selftest {
int step = -1, fails = 0;
uint32_t at = 0, heap0 = 0;
uint32_t worst_frame = 0;
uint32_t min_largest = UINT32_MAX;

void out(const char *kind, const char *what, const char *fmt, ...) {
    char d[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(d, sizeof d, fmt, ap);
    va_end(ap);
    if (!strcmp(kind, "FAIL")) fails++;
    Serial.printf("# st %s %s: %s\n", kind, what, d);
}
void check(bool ok, const char *what, const char *fmt, ...) {
    char d[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(d, sizeof d, fmt, ap);
    va_end(ap);
    out(ok ? "ok" : "FAIL", what, "%s", d);
}
int count_objs(lv_obj_t *o) {
    int n = 1;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) n += count_objs(lv_obj_get_child(o, i));
    return n;
}
uint32_t largest() { return heap_caps_get_largest_free_block(MALLOC_CAP_8BIT); }

void start() {
    step = 0;
    fails = 0;
    worst_frame = 0;
    min_largest = UINT32_MAX;
    at = millis();
    Serial.println("# st start");
}

// One step per call from loop() (the lock is held); returns quickly so the
// network and LVGL keep running between steps.
void run(uint32_t ms) {
    if (step < 0 || (int32_t)(ms - at) < 0) return;
    const int first_screen = 10, last_screen = first_screen + clawd::kScreenCount;
    if (step == 0) {
        Serial.printf("# st info fw: %s, uptime %lu s, reset reason %d\n", CLAWD_FW_VERSION, (unsigned long)(ms / 1000),
                      (int)esp_reset_reason());
        check(ESP.getFreeHeap() > 60000, "heap", "free %u, min %u, largest %u", ESP.getFreeHeap(), ESP.getMinFreeHeap(),
              largest());
        check(largest() > 40000, "heap block for TLS", "largest %u (TLS needs ~40 KB)", largest());
        bool cal = false;
        for (uint16_t v : app.settings.cal) cal |= v != 0;
        check(cal, "touch calibration", cal ? "stored" : "missing");
        std::string js = app.save_json();
        bool saved = storage::save_state(js);
        std::string back = storage::load_state();
        check(saved && back == js, "state save/load", "%u bytes, %s", (unsigned)js.size(),
              saved ? (back == js ? "read back equal" : "read back differs") : "write failed");
        std::unique_ptr<clawd::App> probe(new clawd::App());  // the loop task stack is small
        check(probe->load_json(back.c_str(), back.size()), "state parse", "load_json of the stored state");
        uint8_t lvl = hal::light_level();
        check(lvl <= 100, "light sensor", "level %u (0 dark .. 100 bright)", lvl);
    } else if (step == 1) {
        check(app.sys.wifi, "wifi", "%s, ssid \"%s\", ip %s, rssi %d dBm", app.sys.wifi ? "connected" : "not connected",
              app.sys.ssid.c_str(), app.sys.ip.c_str(), app.sys.rssi);
        if (app.sys.wifi) check(app.sys.rssi > -80, "wifi signal", "%d dBm", app.sys.rssi);
        out("info", "ap", app.sys.ap_mode ? "Clawd-setup is on" : "off");
        check(app.sys.time_valid, "time", "%04d-%02d-%02d %02d:%02d local", app.local.year, app.local.mon, app.local.day,
              app.local.hour, app.local.min);
        const auto &w = app.weather;
        check(w.valid, "weather", "%.1f C, code %d, updated %lld s ago", w.temp, w.code,
              (long long)(w.at ? app.now - w.at : -1));
        for (const auto &r : app.rates.items)
            check(r.valid && r.value > 0, "rate", "%s = %.2f, week %.2f..%.2f", r.code.c_str(), r.value, r.week[0],
                  r.week[6]);
        if (app.settings.ics_url.empty()) out("info", "calendar", "no ICS link set");
        else check(app.cal.ok, "calendar", "%u events", (unsigned)app.cal.events.size());
        out("info", "bridge", app.sys.bridge ? "connected" : "not connected (run tools/fake-bridge.mjs to test)");
        Serial.printf("# st net %s %s\n", app.sys.ip.c_str(), net::web_key().c_str());
    } else if (step >= 2 && step < 8) {  // LED: red, green, blue, white, off
        static const uint8_t c[6][3] = {{60, 0, 0}, {0, 60, 0}, {0, 0, 60}, {40, 40, 40}, {0, 0, 0}, {0, 0, 0}};
        hal::led(c[step - 2][0], c[step - 2][1], c[step - 2][2]);
        if (step == 2) out("info", "led", "red, green, blue, white for 0.5 s each — look at the board");
        at = ms + 500;
        step++;
        return;
    } else if (step == 8) {
        shell->go(clawd::ScreenId::Home);
        at = ms + 1500;
        step = first_screen;
        heap0 = 0;
        return;
    } else if (step >= first_screen && step <= last_screen) {
        // measure the screen opened by the previous step, then open the next one
        if (step > first_screen) {
            auto id = (clawd::ScreenId)(step - first_screen - 1);
            const char *name = ui::app_info(id).name;
            bool shown = shell->current() == id;
            lv_obj_invalidate(lv_screen_active());
            uint32_t t = micros();
            lv_refr_now(nullptr);
            uint32_t frame = (micros() - t) / 1000;
            if (frame > worst_frame) worst_frame = frame;
            uint32_t lg = largest();
            if (lg < min_largest) min_largest = lg;
            check(shown && ESP.getFreeHeap() > 40000 && frame < 400, "screen",
                  "%-2d %s: %s, full frame %u ms, %d objects, heap %u, largest %u", (int)id, name,
                  shown ? "shown" : "NOT shown", frame, count_objs(lv_screen_active()), ESP.getFreeHeap(), lg);
        } else {
            heap0 = ESP.getFreeHeap();
        }
        if (step < last_screen) shell->go((clawd::ScreenId)(step - first_screen));
        else shell->go(clawd::ScreenId::Home);
        at = ms + 1500;  // swipe animation + first data refresh
        step++;
        return;
    } else if (step == last_screen + 1) {
        int32_t lost = (int32_t)heap0 - (int32_t)ESP.getFreeHeap();
        check(lost < 12000, "heap after all screens", "home before %u, after %u (%+d)", heap0, ESP.getFreeHeap(),
              -lost);
        check(worst_frame < 250, "slowest full frame", "%u ms", worst_frame);
        check(min_largest > 30000, "smallest largest block", "%u", min_largest);
        // stack high-water marks: the least free stack each task has had (bytes)
        for (const char *t : {"loopTask", "fetch", "async_tcp"}) {
            TaskHandle_t h = xTaskGetHandle(t);
            if (h) out("info", "stack", "%s: %u B never used", t, (unsigned)uxTaskGetStackHighWaterMark(h));
        }
        Serial.printf("# st done %d\n", fails);
        step = -1;
        return;
    }
    step++;
    at = ms + 50;
}
}  // namespace selftest

void setup() {
    Serial.setRxBufferSize(8192);  // the USB bridge sends bursts of JSON lines (default 256 B drops them)
    Serial.begin(115200);
    g_lock = xSemaphoreCreateRecursiveMutex();
    // reset reason: 1 power-on, 3 software (OTA, reboot), 4 panic, 5–7 watchdogs, 9 brownout
    Serial.printf("# Clawd OS " CLAWD_FW_VERSION ", reset reason %d\n", (int)esp_reset_reason());

    bool fs_ok = storage::begin();
    std::string st = storage::load_state();
    Serial.printf("# boot: state loaded, flash fs %d, heap %u\n", (int)fs_ok, ESP.getFreeHeap());
    if (!st.empty() && !app.load_json(st.c_str(), st.size())) Serial.println("# state: parse failed, defaults");
    app.sys.fw = CLAWD_FW_VERSION;
    app.rand32 = []() -> uint32_t { return esp_random(); };
    app.effect = effect;
    app.request_save = []() { hal::request_save(); };
    app.send = [](const std::string &s) { net::send(s); };

    display::begin();
    Serial.printf("# boot: display, heap %u\n", ESP.getFreeHeap());
    display::apply_calibration(app.settings.cal);
    display::set_touch_hook([]() {
        if (shell) shell->user_activity();
    });
    apply_settings();
    Serial.println("# boot: settings");

    shell = new ui::Shell(app);
    shell->begin();
    Serial.printf("# boot: ui, heap %u\n", ESP.getFreeHeap());
    // No stored touch calibration yet (fresh device): calibrate before anything else.
    bool calibrated = false;
    for (uint16_t v : app.settings.cal) calibrated |= v != 0;
#ifndef CLAWD_QEMU
    if (!calibrated) g_calibrate = true;  // (the emulator has no touch to calibrate)
#endif
    app.set_clock = [](int64_t utc) {
        struct timeval tv = {(time_t)utc, 0};
        settimeofday(&tv, nullptr);
    };
    net::begin(app);
    Serial.printf("# boot: net, heap %u largest %u\n", ESP.getFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

#define CP(tag) do { static bool once = true; if (once) { once = false; Serial.println("# loop: " tag); } } while (0)

void loop() {
    uint32_t ms = millis();
    if (g_calibrate) {
        g_calibrate = false;
        uint16_t cal[8];
        if (display::run_calibration(cal)) {
            ClawdGuard g;
            for (int i = 0; i < 8; i++) app.settings.cal[i] = cal[i];
            display::apply_calibration(cal);
            app.saved_changed();
        }
    }
    {
        ClawdGuard g;
        app.set_time(net::utc_now(), net::time_synced());
        app.sys.free_heap = ESP.getFreeHeap();
        app.sys.min_free_heap = ESP.getMinFreeHeap();
        app.tick();
        CP("tick");
        update_night(ms);
        CP("night");
        if (g_settings_dirty) {
            g_settings_dirty = false;
            apply_settings();
            shell->rebuild();
            net::refresh_data();
        }
        shell->loop(ms);
        CP("shell");
        lv_timer_handler();
        static bool first_frame = true;
        if (first_frame) {
            first_frame = false;
            Serial.println("# boot: first frame");
        }
        if (net::take_selftest()) selftest::start();
        selftest::run(ms);
        if (selftest::step < 0) update_led(ms);
        CP("led");
        if (g_wake) {  // a cue (permission, reminder, focus end…) wakes the screen for 30 s
            g_wake = false;
            wake_until_ms = ms + 30000;
            shell->user_activity();
        }
    }
    net::loop();
        CP("net");

    if (hal::take_save_request()) last_save_ms = last_save_ms ? last_save_ms : ms;
    if (last_save_ms && ms - last_save_ms > 3000) {
        save_state();
        last_save_ms = 0;
    }
#ifndef CLAWD_QEMU
    // heap diagnostics on the serial log (TLS needs a large contiguous block)
    static uint32_t last_heap = 0;
    if (ms - last_heap > 30000) {
        last_heap = ms;
        Serial.printf("# heap %u min %u largest %u\n", ESP.getFreeHeap(), ESP.getMinFreeHeap(),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    }
#endif
#ifdef CLAWD_QEMU
    // diagnostics for tools/qemu-test.mjs
    static uint32_t last_diag = 0;
    static std::string last_code;
    if (ms - last_diag > 5000) {
        last_diag = ms;
        Serial.printf("# heap %u min %u screen %d time %d perms %d first_run %d\n", ESP.getFreeHeap(),
                      ESP.getMinFreeHeap(), (int)shell->current(), (int)app.sys.time_valid, (int)app.perms.size(),
                      (int)!app.settings.first_run_done);
    }
    if (app.sys.pair_code != last_code) {
        last_code = app.sys.pair_code;
        if (!last_code.empty()) Serial.printf("# pair code %s\n", last_code.c_str());
    }
#endif
    // OTA rollback guard (D-48): a new image is confirmed after 60 s of normal work
    if (!ota_confirmed && ms > 60000) {
        ota_confirmed = true;
        esp_ota_mark_app_valid_cancel_rollback();
    }
    delay(2);
}
