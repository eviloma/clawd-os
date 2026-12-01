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
    lv_obj_t *w = panel(p, x, y, 70, 30);
    label(w, name, F12, col::muted, 0, 0);
    char b[8];
    snprintf(b, sizeof b, "%d%%", v);
    lv_obj_t *pl = label(w, b, F12, v < 25 ? col::red : col::ink, 0, 0);
    lv_obj_align(pl, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_t *br = bar(w, 0, 18, 70, 6, col::card2, color);
    bar_set(br, v * 10, v < 25 ? col::red : color);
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

}  // namespace ui
