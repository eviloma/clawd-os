// Clawd OS — device entry point (ESP32-2432S028R).
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <freertos/semphr.h>
#include <lvgl.h>
#include <sys/time.h>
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
void service();
bool take_save_request();
}  // namespace hal

static SemaphoreHandle_t g_lock;
void clawd_lock() { xSemaphoreTakeRecursive(g_lock, portMAX_DELAY); }
void clawd_unlock() { xSemaphoreGiveRecursive(g_lock); }

static clawd::App app;
static ui::Shell *shell = nullptr;
static volatile bool g_calibrate = false;
void request_touch_calibration() { g_calibrate = true; }

static uint32_t last_save_ms = 0, last_backup_ms = 0, dark_since = 0;
static bool ota_confirmed = false;

// ---- sound & light cues
static void effect(clawd::Effect e) {
    if (app.settings.dnd && e != clawd::Effect::Alarm) return;
    static const uint16_t perm[] = {1320, 70, 0, 60, 1320, 70};
    static const uint16_t remind[] = {988, 90, 0, 80, 1319, 120};
    static const uint16_t focus_end[] = {784, 120, 988, 120, 1175, 220};
    static const uint16_t break_end[] = {1175, 120, 784, 160};
    static const uint16_t new_year[] = {523, 150, 659, 150, 784, 150, 1047, 300, 0, 100, 784, 150, 1047, 400};
    static const uint16_t toast[] = {1568, 50};
    switch (e) {
        case clawd::Effect::Perm: hal::melody(perm, 3); break;
        case clawd::Effect::Reminder: hal::melody(remind, 3); break;
        case clawd::Effect::FocusEnd: hal::melody(focus_end, 3); break;
        case clawd::Effect::BreakEnd: hal::melody(break_end, 2); break;
        case clawd::Effect::NewYear: hal::melody(new_year, 7); break;
        case clawd::Effect::Toast: hal::melody(toast, 1); break;
        default: break;
    }
}

static void update_led(uint32_t ms) {
    uint8_t r = 0, g = 0, b = 0;
    float pulse = 0.5f + 0.5f * sinf(ms / 300.0f);
    if (!app.perms.empty()) {  // waiting for permission: yellow pulse (design-spec rule 2)
        r = (uint8_t)(120 * pulse + 20);
        g = (uint8_t)(90 * pulse + 15);
    } else if (app.ringing_alarm >= 0 || app.salute_until > app.now) {  // rainbow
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

static void alarm_sound(uint32_t ms) {
    static uint32_t next = 0;
    if (app.ringing_alarm < 0) return;
    if ((int32_t)(ms - next) < 0) return;
    next = ms + 1200;
    static const uint16_t ring[] = {880, 150, 0, 80, 1320, 150, 0, 80, 880, 150};
    hal::melody(ring, 5);
}

static void apply_settings() {
    hal::set_volume(app.settings.volume);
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
    int bl = night && !display::touched_recently(30000) ? 3 : app.settings.brightness;
    if (bl != last_bl) {
        last_bl = bl;
        hal::set_backlight(bl);
    }
}

static void save_state(bool backup) {
    std::string js;
    {
        ClawdGuard g;
        js = app.save_json();
    }
    storage::save_state(js, backup);
}

void setup() {
    Serial.setRxBufferSize(8192);  // the USB bridge sends bursts of JSON lines (default 256 B drops them)
    Serial.begin(115200);
    g_lock = xSemaphoreCreateRecursiveMutex();
    Serial.println("# Clawd OS " CLAWD_FW_VERSION);

    bool sd = storage::begin();
    std::string st = storage::load_state();
    Serial.println("# boot: state loaded");
    if (!st.empty() && !app.load_json(st.c_str(), st.size())) Serial.println("# state: parse failed, defaults");
    app.sys.sd = sd;
    app.sys.fw = CLAWD_FW_VERSION;
    app.rand32 = []() -> uint32_t { return esp_random(); };
    app.effect = effect;
    app.request_save = []() { hal::request_save(); };
    app.send = [](const std::string &s) { net::send(s); };

    display::begin();
    Serial.println("# boot: display");
    display::apply_calibration(app.settings.cal);
    display::set_touch_hook([]() {
        if (shell) shell->user_activity();
    });
    apply_settings();
    Serial.println("# boot: settings");

    shell = new ui::Shell(app);
    shell->begin();
    Serial.println("# boot: ui");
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
    Serial.println("# boot: net");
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
        update_led(ms);
        CP("led");
        alarm_sound(ms);
        CP("alarm");
        hal::service();  // sound queue is also filled by effects from the network task
        CP("service");
    }
    net::loop();
        CP("net");

    if (hal::take_save_request()) last_save_ms = last_save_ms ? last_save_ms : ms;
    if (last_save_ms && ms - last_save_ms > 3000) {
        bool backup = ms - last_backup_ms > 10 * 60 * 1000;
        save_state(backup);
        if (backup) last_backup_ms = ms;
        last_save_ms = 0;
    }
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
