// The shell: carousel with swipes (D-05, D-28), app list, status bar with
// quiet indicators (D-34), modal overlays (permission, alarm, reminder,
// New Year, pairing, update), toasts and night mode.
#pragma once
#include <lvgl.h>
#include <memory>
#include "core/app.h"
#include "screen.h"

namespace ui {

class Shell {
public:
    explicit Shell(clawd::App &app);
    void begin();
    // Tear everything down and start again (after first run / factory reset).
    void restart();
    // Call often (every LVGL loop iteration); does work at most every 50 ms.
    void loop(uint32_t now_ms);

    // navigation
    void go(clawd::ScreenId id);       // carousel screen if it is there, else open as app
    void open_app(clawd::ScreenId id);
    void open_list();
    void back_to_carousel();
    void swipe(int dir);               // +1 = next, -1 = previous
    void user_activity();              // any touch: wakes night mode
    clawd::ScreenId current() const { return cur_id_; }
    bool in_list() const { return mode_ == Mode::List; }
    bool animating() const { return animating_; }
    void rebuild();                    // settings changed (carousel order etc.)
    void toast(const std::string &s);

    clawd::App &app;

private:
    enum class Mode : uint8_t { Carousel, App, List, FirstRun };
    void show(std::unique_ptr<Screen> s, int dir);
    void build_chrome();
    void update_chrome();
    void update_overlay();
    void update_night(uint32_t now_ms);
    void update_boot(uint32_t now_ms);
    void subscribe_for(Screen *s);
    void finish_anim();
    static void gesture_cb(lv_event_t *e);
    static void any_press_cb(lv_event_t *e);

    Mode mode_ = Mode::Carousel;
    int car_idx_ = 0;
    clawd::ScreenId cur_id_ = clawd::ScreenId::Home;
    std::unique_ptr<Screen> cur_, old_;
    lv_obj_t *scr_ = nullptr, *stage_ = nullptr;
    // chrome
    lv_obj_t *sb_ = nullptr, *sb_time_ = nullptr, *sb_right_ = nullptr;
    lv_obj_t *dots_ = nullptr, *list_btn_ = nullptr, *close_btn_ = nullptr;
    // overlays
    lv_obj_t *ov_ = nullptr;
    int ov_kind_ = 0;
    std::string ov_key_;
    lv_obj_t *toast_ = nullptr;
    uint32_t toast_until_ = 0;
    lv_obj_t *night_ = nullptr, *boot_ = nullptr;
    uint32_t boot_started_ = 0;
    bool boot_done_ = false;
    uint32_t last_touch_ms_ = 0, last_update_ms_ = 0, last_frame_ms_ = 0;
    uint32_t seen_rev_ = 0;
    int64_t seen_sec_ = 0;
    bool animating_ = false;
    bool subscribed_pc_ = false, subscribed_media_ = false;
    friend struct Overlays;
};

}  // namespace ui
