// Clawd drawn from LVGL primitives (design-spec §3): orange rounded body,
// eyes in the background colour, four legs, two arms, outfits on top.
#pragma once
#include <lvgl.h>
#include "core/pet.h"

namespace ui {

enum class Pose : uint8_t { Stand, Sit, Work, Wave, HoldUp, Jump };

// Costumes used by app screens only (outside the shop catalogue ids).
constexpr int kCostumeHardHat = 100, kCostumeTie = 101, kCostumeRocket = 102;

class ClawdView {
public:
    // scale: 100 = mockup size (body 96×66). Origin = top-left of the bounding
    // box (124×108 at 100%; the top 24 px are reserved for hats).
    ClawdView(lv_obj_t *parent, int x, int y, int scale = 100);
    ~ClawdView();
    ClawdView(const ClawdView &) = delete;
    ClawdView &operator=(const ClawdView &) = delete;

    void set_emotion(clawd::Emotion e);
    void set_pose(Pose p);
    void set_outfit(int item_id);  // -1 = none
    void set_sweat(bool on);
    void set_bob(bool on);         // idle breathing animation
    void set_pos(int x, int y);
    lv_obj_t *root() const { return root_; }
    int width() const { return S(124); }
    int height() const { return S(108); }
    static int width_at(int scale) { return 124 * scale / 100; }
    static int height_at(int scale) { return 108 * scale / 100; }
    // Head anchor (for speech bubbles), relative to the parent.
    int head_x() const;
    int head_y() const;

private:
    int S(int v) const { return v * scale_ / 100; }
    void build_eyes();
    void build_outfit();
    void place_arms();
    static void blink_cb(lv_timer_t *t);

    lv_obj_t *root_ = nullptr, *body_ = nullptr, *eyes_ = nullptr, *outfit_ = nullptr;
    lv_obj_t *arm_l_ = nullptr, *arm_r_ = nullptr, *legs_ = nullptr, *sweat_ = nullptr, *zz_ = nullptr;
    lv_obj_t *eye_l_ = nullptr, *eye_r_ = nullptr;
    lv_timer_t *blink_ = nullptr, *blink_open_ = nullptr;
    int scale_;
    clawd::Emotion emo_ = clawd::Emotion::Normal;
    Pose pose_ = Pose::Stand;
    int outfit_id_ = -1;
    bool bob_ = false;
};

}  // namespace ui
