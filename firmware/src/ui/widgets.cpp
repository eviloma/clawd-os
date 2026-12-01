#include "widgets.h"
#include <stdio.h>
#include "theme.h"

namespace ui {

using clawd::Emotion;

lv_obj_t *mini_clawd(lv_obj_t *p, int x, int y, int w, int h, Emotion e, bool sweat) {
    lv_obj_t *b = box(p, x, y, w, h, col::clawd, h / 3);
    lv_obj_add_flag(b, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    int ew = w / 7 + 1, eh = h / 3 + 1, gap = w / 5;
    int cx = w / 2, cy = h / 2;
    switch (e) {
        case Emotion::Happy:
            arc_shape(b, cx - gap / 2 - ew * 2, cy - eh / 2, ew * 2 + 2, 200, 340, 2, col::bg);
            arc_shape(b, cx + gap / 2, cy - eh / 2, ew * 2 + 2, 200, 340, 2, col::bg);
            break;
        case Emotion::Sad:
        case Emotion::Tired:
            box(b, cx - gap / 2 - ew - 2, cy, ew + 3, 3, col::bg, 1);
            box(b, cx + gap / 2, cy, ew + 3, 3, col::bg, 1);
            break;
        case Emotion::Sleep:
            arc_shape(b, cx - gap / 2 - ew * 2, cy - eh, ew * 2 + 2, 20, 160, 2, col::bg);
            arc_shape(b, cx + gap / 2, cy - eh, ew * 2 + 2, 20, 160, 2, col::bg);
            break;
        default:
            box(b, cx - gap / 2 - ew, cy - eh / 2, ew, eh, col::bg, ew);
            box(b, cx + gap / 2, cy - eh / 2, ew, eh, col::bg, ew);
    }
    if (sweat) box(b, w - 4, -4, 7, 9, 0x89dceb, 4);
    return b;
}

lv_obj_t *title(lv_obj_t *p, const char *text, int y) { return label(p, text, F20, col::ink, 12, y); }

lv_obj_t *tabs(lv_obj_t *p, int x, int y, const char *const *names, int n, int active, lv_event_cb_t cb,
               void *user) {
    lv_obj_t *row = panel(p, x, y, LV_SIZE_CONTENT, 28);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 6, 0);
    for (int i = 0; i < n; i++) {
        lv_obj_t *t = lv_button_create(row);
        no_scroll(t);
        lv_obj_set_height(t, 28);
        lv_obj_set_width(t, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_hor(t, 12, 0);
        lv_obj_set_style_radius(t, 14, 0);
        lv_obj_set_style_border_width(t, 0, 0);
        lv_obj_set_style_shadow_width(t, 0, 0);
        lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(t, c(i == active ? col::accent : col::card), 0);
        lv_obj_t *l = label(t, names[i], F12, i == active ? col::bg : col::ink);
        lv_obj_center(l);
        lv_obj_set_user_data(t, (void *)(intptr_t)i);
        if (cb) lv_obj_add_event_cb(t, cb, LV_EVENT_CLICKED, user);
        lv_obj_set_ext_click_area(t, 4);
    }
    return row;
}

void bubble_set(lv_obj_t *bubble, const std::string &text) {
    lv_obj_t *l = (lv_obj_t *)lv_obj_get_user_data(bubble);
    if (l) set_text(l, text);
}

lv_obj_t *need_meter(lv_obj_t *p, int x, int y, const char *name, int v, uint32_t color) {
    // name on top; the bar and the percentage share the second line
    lv_obj_t *w = panel(p, x, y, 74, 32);
    label(w, name, F12, col::muted, 0, 0);
    char b[8];
    snprintf(b, sizeof b, "%d%%", v);
    lv_obj_t *br = bar(w, 0, 19, 38, 6, col::card2, color);
    bar_set(br, v * 10, v < 25 ? col::red : color);
    label_box(w, b, F12, v < 25 ? col::red : col::ink, 40, 14, 34, LV_TEXT_ALIGN_RIGHT);
    return w;
}

void empty_state(lv_obj_t *p, int y, const char *t, const char *hint) {
    label_box(p, t, F16, col::ink, 20, y, W - 40, LV_TEXT_ALIGN_CENTER);
    label_box(p, hint, F12, col::muted, 30, y + 26, W - 60, LV_TEXT_ALIGN_CENTER, true);
}

lv_obj_t *cookie_icon(lv_obj_t *p, int x, int y, int d) {
    lv_obj_t *ck = box(p, x, y, d, d, 0xd9a066, LV_RADIUS_CIRCLE);
    int s = d / 5 > 1 ? d / 5 : 2;
    box(ck, d / 4, d / 4, s, s, col::brown, s);
    box(ck, d * 3 / 5, d / 3, s, s, col::brown, s);
    box(ck, d / 2 - 1, d * 3 / 5, s, s, col::brown, s);
    return ck;
}

lv_obj_t *cookie_pill(lv_obj_t *p, int x, int y, unsigned n) {
    lv_obj_t *pill = box(p, x, y, LV_SIZE_CONTENT, 22, col::card, 11);
    lv_obj_set_style_pad_left(pill, 4, 0);
    lv_obj_set_style_pad_right(pill, 9, 0);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(pill, 5, 0);
    cookie_icon(pill, 0, 0, 14);
    char b[16];
    snprintf(b, sizeof b, "%u", n);
    label(pill, b, F12, col::ink);
    return pill;
}

lv_obj_t *item_icon(lv_obj_t *p, int id, int x, int y) {
    lv_obj_t *o = panel(p, x, y, 36, 26);
    lv_obj_add_flag(o, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    const uint32_t kRed = 0xe8505b, kPurple = 0x8f6bd8, kGold = 0xf9d56e, kGreen = 0x40a02b, kGreen2 = 0x5fae6e;
    switch (id) {
        case 0:  // Santa hat
            box(o, 20, 1, 12, 8, kRed, 4);
            box(o, 6, 5, 24, 14, kRed, 7);
            box(o, 3, 16, 30, 7, col::white, 3);
            circle(o, 32, 4, 4, col::white);
            break;
        case 1:  // scarf
            box(o, 3, 6, 30, 8, kRed, 4);
            box(o, 9, 6, 3, 8, col::white, 0);
            box(o, 19, 6, 3, 8, col::white, 0);
            box(o, 22, 10, 8, 15, kRed, 3);
            box(o, 22, 19, 8, 3, col::white, 0);
            break;
        case 2: {  // wreath
            static const uint32_t cs[] = {col::pink, col::yellow, col::white, col::pink, col::yellow};
            static const int ys[] = {16, 11, 9, 11, 16};
            for (int i = 0; i < 5; i++) circle(o, 6 + i * 6, ys[i], 4, cs[i]);
            box(o, 4, 18, 28, 3, kGreen, 2);
            break;
        }
        case 3:  // sunglasses
            box(o, 2, 8, 14, 10, col::crust, 4);
            box(o, 20, 8, 14, 10, col::crust, 4);
            box(o, 15, 10, 6, 3, col::crust, 0);
            box(o, 5, 10, 5, 2, col::surface2, 1);
            box(o, 23, 10, 5, 2, col::surface2, 1);
            break;
        case 4:  // cap with a leaf
            box(o, 7, 5, 24, 13, col::wood, 6);
            box(o, 2, 15, 18, 5, col::wood, 2);
            circle(o, 28, 6, 5, col::peach);
            break;
        case 5:  // bow
            circle(o, 11, 13, 7, col::pink);
            circle(o, 25, 13, 7, col::pink);
            circle(o, 18, 13, 3, 0xe48fc6);
            break;
        case 6:  // headphones
            arc_shape(o, 5, 1, 26, 180, 360, 4, col::muted);
            box(o, 2, 11, 9, 14, col::accent, 4);
            box(o, 25, 11, 9, 14, col::accent, 4);
            break;
        case 7:  // wizard hat
            box(o, 14, 0, 8, 7, kPurple, 2);
            box(o, 11, 6, 14, 6, kPurple, 2);
            box(o, 8, 11, 20, 7, kPurple, 2);
            box(o, 2, 18, 32, 5, kPurple, 2);
            circle(o, 15, 14, 2, col::yellow);
            break;
        case 8:  // crown
            box(o, 6, 10, 24, 13, kGold, 2);
            box(o, 6, 3, 6, 9, kGold, 2);
            box(o, 15, 1, 6, 11, kGold, 2);
            box(o, 24, 3, 6, 9, kGold, 2);
            circle(o, 18, 16, 3, col::red);
            break;
        case 9:  // glasses
            for (int cx : {10, 26}) {
                lv_obj_t *r = box(o, cx - 7, 6, 14, 14, 0, LV_RADIUS_CIRCLE, LV_OPA_TRANSP);
                lv_obj_set_style_border_width(r, 2, 0);
                lv_obj_set_style_border_color(r, c(col::muted), 0);
            }
            box(o, 16, 11, 4, 2, col::muted, 0);
            break;
        case 10:  // bow tie
            box(o, 4, 7, 12, 12, col::accent, 4);
            box(o, 20, 7, 12, 12, col::accent, 4);
            box(o, 14, 9, 8, 8, 0xa281d6, 2);
            break;
        case 16:  // plant
            circle(o, 12, 9, 6, kGreen);
            circle(o, 18, 6, 6, kGreen2);
            circle(o, 24, 9, 6, kGreen);
            box(o, 11, 14, 14, 11, 0xc4744f, 3);
            break;
        case 17:  // rug
            box(o, 1, 9, 34, 12, 0x7c5c9c, 6);
            box(o, 6, 13, 24, 2, col::pink, 1);
            box(o, 6, 16, 24, 2, col::yellow, 1);
            break;
        case 18:  // poster
            box(o, 8, 1, 20, 24, col::card2, 2);
            box(o, 11, 4, 14, 9, col::accent, 2);
            box(o, 11, 16, 14, 2, col::muted, 1);
            box(o, 11, 20, 9, 2, col::muted, 1);
            break;
        case 19: {  // garland
            box(o, 2, 9, 32, 2, col::muted, 1);
            static const uint32_t cs[] = {col::red, col::yellow, col::green, col::blue, col::pink};
            for (int i = 0; i < 5; i++) circle(o, 4 + i * 7, 13 + (i % 2) * 3, 3, cs[i]);
            break;
        }
        case 20:  // coffee machine
            box(o, 9, 2, 18, 22, col::surface2, 3);
            box(o, 12, 5, 12, 4, col::crust, 1);
            box(o, 14, 15, 8, 7, col::white, 2);
            break;
        case 21:  // lava lamp
            box(o, 13, 2, 10, 19, 0x6c3b8f, 5);
            circle(o, 18, 8, 3, col::peach);
            circle(o, 17, 15, 2, col::peach);
            box(o, 11, 20, 14, 5, col::surface2, 2);
            break;
        case 22:  // aquarium
            box(o, 2, 4, 32, 20, 0x1e66f5, 4, LV_OPA_70);
            box(o, 7, 10, 8, 5, col::peach, 3);
            box(o, 21, 15, 6, 4, col::yellow, 2);
            break;
        case 23:  // Christmas tree
            box(o, 16, 21, 4, 5, col::wood, 1);
            box(o, 7, 14, 22, 8, kGreen, 4);
            box(o, 10, 8, 16, 8, kGreen, 4);
            box(o, 13, 3, 10, 7, kGreen, 3);
            circle(o, 18, 2, 2, col::yellow);
            break;
        default:
            circle(o, 18, 13, 9, col::muted);
    }
    return o;
}

}  // namespace ui
