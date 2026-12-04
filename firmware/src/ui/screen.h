// Base class for every app screen + the app registry (names, icons, hints).
#pragma once
#include <lvgl.h>
#include <functional>
#include <memory>
#include <string>
#include "core/app.h"

namespace ui {

class Shell;

class Screen {
public:
    explicit Screen(clawd::App &a) : app(a) {}
    virtual ~Screen() { *alive_ = false; }
    // Deferred call that is skipped if the screen is gone by then.
    void later(std::function<void()> fn);
    // Build into `root` (320×240). The shell overlays the status bar (top 20 px)
    // and, in the carousel, dots + list button (bottom ~30 px).
    virtual void build(lv_obj_t *root) = 0;
    // Called when app.rev changed and at least once a second.
    virtual void update() {}
    // Called every frame (~30 Hz) — games and animations.
    virtual void frame(uint32_t dt_ms) { (void)dt_ms; }
    // streaming data this screen needs from the bridge (clawd::Topic bits)
    virtual uint8_t topics() const { return 0; }
    virtual bool swipe_ok() const { return true; }       // games capture taps
    // vertical swipe on the screen: -1 up, +1 down (pages inside an app)
    virtual void vswipe(int dir) { (void)dir; }
    virtual bool status_bar() const { return true; }
    // false while the screen draws its own buttons in the corners (games in play)
    virtual bool chrome() const { return true; }
    virtual uint32_t status_color() const { return 0xa6adc8; }

    clawd::App &app;
    Shell *shell = nullptr;
    lv_obj_t *root = nullptr;

private:
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

struct AppInfo {
    clawd::ScreenId id;
    const char *name;
    uint32_t color;
    const char *symbol;  // LV_SYMBOL_* or short text
};

const AppInfo &app_info(clawd::ScreenId id);
// Live hint for the app list ("37%", "3°", "18:24", "голодний"…).
std::string app_hint(const clawd::App &a, clawd::ScreenId id);
std::unique_ptr<Screen> make_screen(clawd::ScreenId id, clawd::App &a);
std::unique_ptr<Screen> make_first_run(clawd::App &a);
std::unique_ptr<Screen> make_app_list(clawd::App &a);

}  // namespace ui
