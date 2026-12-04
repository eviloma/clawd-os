#include "clawd.h"
#include "theme.h"

namespace ui {

using clawd::Emotion;

static constexpr uint32_t kSantaRed = 0xe8505b;
static constexpr uint32_t kPurple = 0x8f6bd8;
static constexpr uint32_t kGold = 0xf9d56e;

ClawdView::ClawdView(lv_obj_t *parent, int x, int y, int scale) : scale_(scale) {
    root_ = panel(parent, x, y, S(124), S(108));
    lv_obj_add_flag(root_, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    // Hats, raised paws and "z Z" stick out of the box. When the box moves
    // (bobbing, jumping) LVGL must redraw that margin too, or it leaves trails.
    lv_obj_add_event_cb(
        root_,
        [](lv_event_t *e) {
            int32_t *s = static_cast<int32_t *>(lv_event_get_param(e));
            int32_t need = (int32_t)(intptr_t)lv_event_get_user_data(e);
            if (*s < need) *s = need;
        },
        LV_EVENT_REFR_EXT_DRAW_SIZE, (void *)(intptr_t)S(40));
    lv_obj_refresh_ext_draw_size(root_);
    // arms behind the body
    arm_l_ = box(root_, 0, S(42), S(14), S(24), col::clawd, S(7));
    arm_r_ = box(root_, S(110), S(42), S(14), S(24), col::clawd, S(7));
    legs_ = panel(root_, 0, S(84), S(124), S(20));
    static const int kLegX[] = {26, 48, 68, 88};
    for (int lx : kLegX) {
        lv_obj_t *leg = box(legs_, S(lx), 0, S(12), S(18), col::clawd, S(6));
        (void)leg;
    }
    body_ = box(root_, S(14), S(24), S(96), S(66), col::clawd, S(20));
    eyes_ = panel(root_, 0, 0, S(124), S(108));
    lv_obj_add_flag(eyes_, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    outfit_ = panel(root_, 0, 0, S(124), S(108));
    lv_obj_add_flag(outfit_, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    build_eyes();
    blink_ = lv_timer_create(blink_cb, 3700 + (lv_rand(0, 1200)), this);
}

ClawdView::~ClawdView() {
    if (blink_) lv_timer_delete(blink_);
    if (blink_open_) lv_timer_delete(blink_open_);
    // root_ is deleted together with its parent screen
}

int ClawdView::head_x() const { return lv_obj_get_x(root_) + S(62); }
int ClawdView::head_y() const { return lv_obj_get_y(root_) + S(24); }

void ClawdView::set_pos(int x, int y) { lv_obj_set_pos(root_, x, y); }

void ClawdView::blink_cb(lv_timer_t *t) {
    auto *self = static_cast<ClawdView *>(lv_timer_get_user_data(t));
    if (self->emo_ != Emotion::Normal || !self->eye_l_) return;
    // close for a moment: shrink eyes, then restore via a one-shot timer
    int h = self->S(4);
    for (lv_obj_t *e : {self->eye_l_, self->eye_r_}) {
        lv_obj_set_height(e, h);
        lv_obj_set_y(e, self->S(55));
    }
    if (self->blink_open_) return;
    self->blink_open_ = lv_timer_create(
        [](lv_timer_t *tt) {
            auto *s = static_cast<ClawdView *>(lv_timer_get_user_data(tt));
            s->blink_open_ = nullptr;  // LVGL deletes a timer whose repeat count ran out
            if (s->emo_ == Emotion::Normal && s->eye_l_) {
                for (lv_obj_t *e : {s->eye_l_, s->eye_r_}) {
                    lv_obj_set_height(e, s->S(20));
                    lv_obj_set_y(e, s->S(47));
                }
            }
        },
        140, self);
    lv_timer_set_repeat_count(self->blink_open_, 1);
}

void ClawdView::set_emotion(Emotion e) {
    if (e == emo_ && eye_l_) return;
    emo_ = e;
    build_eyes();
}

void ClawdView::build_eyes() {
    lv_obj_clean(eyes_);
    eye_l_ = eye_r_ = nullptr;
    sweat_ = nullptr;
    zz_ = nullptr;
    const int lx = 41, rx = 83, cy = 57;  // eye centres
    auto oval = [&](int cx, int w, int h) { return box(eyes_, S(cx - w / 2), S(cy - h / 2), S(w), S(h), col::bg, S(w)); };
    switch (emo_) {
        case Emotion::Normal:
            eye_l_ = oval(lx, 14, 20);
            eye_r_ = oval(rx, 14, 20);
            break;
        case Emotion::Happy:
            arc_shape(eyes_, S(lx - 11), S(cy - 8), S(22), 200, 340, S(5), col::bg);
            arc_shape(eyes_, S(rx - 11), S(cy - 8), S(22), 200, 340, S(5), col::bg);
            break;
        case Emotion::Sleep:
            arc_shape(eyes_, S(lx - 10), S(cy - 16), S(20), 20, 160, S(4), col::bg);
            arc_shape(eyes_, S(rx - 10), S(cy - 16), S(20), 20, 160, S(4), col::bg);
            zz_ = label(eyes_, "z Z", F16, col::muted, S(112), S(4));
            break;
        case Emotion::Sad:
        case Emotion::Tired:
            box(eyes_, S(lx - 8), S(cy), S(16), S(4), col::bg, S(2));
            box(eyes_, S(rx - 8), S(cy), S(16), S(4), col::bg, S(2));
            if (emo_ == Emotion::Sad) {
                // little worried brows
                box(eyes_, S(lx - 8), S(cy - 12), S(12), S(3), col::bg, S(2));
                box(eyes_, S(rx - 4), S(cy - 12), S(12), S(3), col::bg, S(2));
            }
            break;
        case Emotion::Surprised:
        case Emotion::Worried: {
            lv_obj_t *a = oval(lx, 18, 24);
            lv_obj_t *b = oval(rx, 18, 24);
            circle(a, S(12), S(7), S(3), col::white);
            circle(b, S(12), S(7), S(3), col::white);
            break;
        }
    }
    if (emo_ == Emotion::Worried) set_sweat(true);
    build_outfit();
}

void ClawdView::set_sweat(bool on) {
    if (on && !sweat_) {
        sweat_ = box(eyes_, S(102), S(30), S(8), S(11), col::blue, S(5));
    } else if (!on && sweat_) {
        lv_obj_delete(sweat_);
        sweat_ = nullptr;
    }
}

void ClawdView::set_outfit(int id) {
    if (id == outfit_id_) return;
    outfit_id_ = id;
    build_outfit();
}

void ClawdView::build_outfit() {
    lv_obj_clean(outfit_);
    lv_obj_t *o = outfit_;
    switch (outfit_id_) {
        case 0:  // Santa hat
            box(o, S(84), S(2), S(18), S(12), kSantaRed, S(6));
            box(o, S(30), S(6), S(64), S(22), kSantaRed, S(11));
            box(o, S(24), S(21), S(76), S(9), col::white, S(5));
            circle(o, S(102), S(8), S(6), col::white);
            break;
        case 1:  // scarf
            box(o, S(14), S(72), S(96), S(11), kSantaRed, S(5));
            box(o, S(30), S(72), S(6), S(11), col::white, 0);
            box(o, S(60), S(72), S(6), S(11), col::white, 0);
            box(o, S(86), S(76), S(13), S(22), kSantaRed, S(4));
            box(o, S(86), S(88), S(13), S(4), col::white, 0);
            break;
        case 2: {  // wreath
            static const uint32_t cols[] = {col::pink, col::yellow, col::white, col::green, col::pink,
                                            col::yellow, col::white, col::green};
            for (int i = 0; i < 8; i++) circle(o, S(24 + i * 11), S(24 - (i == 0 || i == 7 ? 0 : (i == 1 || i == 6 ? 3 : 5))), S(5), cols[i]);
            break;
        }
        case 3:  // sunglasses
            box(o, S(28), S(48), S(26), S(16), col::crust, S(6));
            box(o, S(70), S(48), S(26), S(16), col::crust, S(6));
            box(o, S(52), S(52), S(20), S(4), col::crust, 0);
            box(o, S(32), S(51), S(8), S(3), col::surface2, S(1));
            box(o, S(74), S(51), S(8), S(3), col::surface2, S(1));
            break;
        case 4:  // cap with a leaf
            box(o, S(28), S(10), S(68), S(20), col::wood, S(10));
            box(o, S(18), S(24), S(46), S(7), col::wood, S(3));
            circle(o, S(82), S(11), S(7), col::peach);
            circle(o, S(92), S(14), S(5), col::yellow);
            break;
        case 5:  // bow
            circle(o, S(96), S(24), S(8), col::pink);
            circle(o, S(112), S(24), S(8), col::pink);
            circle(o, S(104), S(24), S(4), 0xe48fc6);
            break;
        case 6:  // headphones
            arc_shape(o, S(8), S(4), S(108), 200, 340, S(6), col::card2);
            box(o, S(4), S(38), S(16), S(26), col::card2, S(7));
            box(o, S(104), S(38), S(16), S(26), col::card2, S(7));
            box(o, S(8), S(43), S(8), S(16), col::accent, S(4));
            box(o, S(108), S(43), S(8), S(16), col::accent, S(4));
            break;
        case 7:  // wizard hat
            box(o, S(24), S(22), S(76), S(7), kPurple, S(3));
            box(o, S(36), S(14), S(52), S(10), kPurple, S(2));
            box(o, S(44), S(6), S(36), S(10), kPurple, S(2));
            box(o, S(52), S(0), S(20), S(8), kPurple, S(3));
            circle(o, S(50), S(16), S(2), col::yellow);
            circle(o, S(72), S(10), S(2), col::yellow);
            break;
        case 8:  // crown
            box(o, S(36), S(12), S(52), S(14), kGold, S(3));
            box(o, S(36), S(3), S(11), S(12), kGold, S(2));
            box(o, S(57), S(0), S(11), S(14), kGold, S(2));
            box(o, S(77), S(3), S(11), S(12), kGold, S(2));
            circle(o, S(62), S(19), S(3), col::red);
            break;
        case 9: {  // glasses
            for (int cx : {41, 83}) {
                lv_obj_t *r = box(o, S(cx - 13), S(44), S(26), S(26), 0, LV_RADIUS_CIRCLE, LV_OPA_TRANSP);
                lv_obj_set_style_border_width(r, S(3) ? S(3) : 1, 0);
                lv_obj_set_style_border_color(r, c(col::crust), 0);
            }
            box(o, S(54), S(55), S(16), S(3), col::crust, 0);
            break;
        }
        case 10:  // bow tie
            box(o, S(46), S(80), S(14), S(12), col::accent, S(4));
            box(o, S(64), S(80), S(14), S(12), col::accent, S(4));
            box(o, S(58), S(82), S(8), S(8), 0xa281d6, S(2));
            break;
        // costumes of the wave-2 apps (not in the shop)
        case kCostumeHardHat:  // Session, normal mode
            box(o, S(30), S(4), S(64), S(24), col::yellow, S(12));
            box(o, S(20), S(22), S(84), S(8), col::yellow, S(4));
            box(o, S(58), S(4), S(8), S(20), 0xe5c890, S(3));
            break;
        case kCostumeTie:  // Rates, the trader
            box(o, S(55), S(76), S(14), S(8), 0x5b7fd6, S(2));
            box(o, S(57), S(82), S(10), S(16), col::blue, S(3));
            break;
        case kCostumeRocket:  // Session, auto mode: a jetpack with flames
            box(o, S(0), S(40), S(14), S(36), col::card2, S(5));
            box(o, S(110), S(40), S(14), S(36), col::card2, S(5));
            circle(o, S(7), S(82), S(5), col::peach);
            circle(o, S(117), S(82), S(5), col::peach);
            circle(o, S(7), S(80), S(3), col::yellow);
            circle(o, S(117), S(80), S(3), col::yellow);
            break;
        default:
            break;
    }
}

void ClawdView::set_pose(Pose p) {
    pose_ = p;
    place_arms();
    if (p == Pose::Sit) {
        lv_obj_add_flag(legs_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(legs_, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_y(legs_, S(p == Pose::Jump ? 80 : 84));
}

void ClawdView::place_arms() {
    auto rot = [&](lv_obj_t *a, int x, int y, int deg10) {
        lv_obj_set_pos(a, S(x), S(y));
        lv_obj_set_style_transform_pivot_x(a, S(7), 0);
        lv_obj_set_style_transform_pivot_y(a, S(4), 0);
        lv_obj_set_style_transform_rotation(a, deg10, 0);
    };
    switch (pose_) {
        case Pose::Work:  // right paw reaches for the keyboard
            rot(arm_l_, 0, 42, 0);
            rot(arm_r_, 104, 54, -750);
            break;
        case Pose::Wave:  // right paw raised
            rot(arm_l_, 0, 42, 0);
            rot(arm_r_, 104, 50, -1500);
            break;
        case Pose::HoldUp:  // both paws up (sign, bell, antenna)
            rot(arm_l_, 6, 50, 1600);
            rot(arm_r_, 104, 50, -1600);
            break;
        case Pose::Jump:  // paws out to the sides
            rot(arm_l_, 6, 52, 1050);
            rot(arm_r_, 104, 52, -1050);
            break;
        default:
            rot(arm_l_, 0, 42, 0);
            rot(arm_r_, 110, 42, 0);
            break;
    }
}

static void bob_exec(void *obj, int32_t v) { lv_obj_set_style_translate_y((lv_obj_t *)obj, v, 0); }

void ClawdView::set_bob(bool on) {
    if (on == bob_) return;
    bob_ = on;
    if (on) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, root_);
        lv_anim_set_exec_cb(&a, bob_exec);
        lv_anim_set_values(&a, 0, -S(3));
        lv_anim_set_duration(&a, 1100);
        lv_anim_set_playback_duration(&a, 1100);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
        lv_anim_start(&a);
    } else {
        lv_anim_delete(root_, bob_exec);
        lv_obj_set_style_translate_y(root_, 0, 0);
    }
}

}  // namespace ui
