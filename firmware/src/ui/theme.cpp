#include "theme.h"
#include "screen.h"
#include <string.h>

LV_FONT_DECLARE(clawd_f12)
LV_FONT_DECLARE(clawd_f14)
LV_FONT_DECLARE(clawd_f16)
LV_FONT_DECLARE(clawd_f20)
LV_FONT_DECLARE(clawd_f30)
LV_FONT_DECLARE(clawd_f54)
LV_FONT_DECLARE(clawd_hand20)

namespace ui {

const lv_font_t *const F12 = &clawd_f12;
const lv_font_t *const F14 = &clawd_f14;
const lv_font_t *const F16 = &clawd_f16;
const lv_font_t *const F20 = &clawd_f20;
const lv_font_t *const F30 = &clawd_f30;
const lv_font_t *const F54 = &clawd_f54;
const lv_font_t *const HAND = &clawd_hand20;

void init_theme() {}

bool fits(const lv_font_t *font, const char *text, int width) {
    lv_point_t sz;
    lv_text_get_size(&sz, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return sz.x <= width;
}

void defer(std::function<void()> fn) {
    auto *f = new std::function<void()>(std::move(fn));
    lv_async_call(
        [](void *p) {
            auto *fp = static_cast<std::function<void()> *>(p);
            (*fp)();
            delete fp;
        },
        f);
}

void no_scroll(lv_obj_t *o) {
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICK_FOCUSABLE);
}

lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h, uint32_t color, int radius, lv_opa_t opa) {
    lv_obj_t *o = lv_obj_create(p);
    no_scroll(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    // Without a theme LVGL already has no border, no padding and a transparent
    // background, so only what differs is stored (local styles cost RAM per object).
    if (opa != LV_OPA_TRANSP) {
        lv_obj_set_style_bg_color(o, c(color), 0);
        lv_obj_set_style_bg_opa(o, opa, 0);
    }
    if (radius) lv_obj_set_style_radius(o, radius, 0);
    return o;
}

lv_obj_t *circle(lv_obj_t *p, int cx, int cy, int r, uint32_t color, lv_opa_t opa) {
    return box(p, cx - r, cy - r, 2 * r, 2 * r, color, LV_RADIUS_CIRCLE, opa);
}

lv_obj_t *panel(lv_obj_t *p, int x, int y, int w, int h) {
    lv_obj_t *o = box(p, x, y, w, h, 0, 0, LV_OPA_TRANSP);
    return o;
}

lv_obj_t *label(lv_obj_t *p, const char *text, const lv_font_t *font, uint32_t color, int x, int y) {
    lv_obj_t *l = lv_label_create(p);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, c(color), 0);
    lv_obj_set_pos(l, x, y);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

lv_obj_t *label_box(lv_obj_t *p, const char *text, const lv_font_t *font, uint32_t color, int x, int y, int w,
                    lv_text_align_t align, bool wrap) {
    lv_obj_t *l = label(p, text, font, color, x, y);
    lv_obj_set_width(l, w);
    lv_obj_set_style_text_align(l, align, 0);
    lv_label_set_long_mode(l, wrap ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
    if (!wrap) lv_obj_set_height(l, lv_font_get_line_height(font));  // single line, "…" when too long
    return l;
}

void set_text(lv_obj_t *l, const std::string &s) {
    if (!l) return;
    const char *cur = lv_label_get_text(l);
    if (cur && s == cur) return;
    lv_label_set_text(l, s.c_str());
}

static void style_btn(lv_obj_t *b, uint32_t bg, int radius) {
    lv_obj_set_style_bg_color(b, c(bg), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, radius, 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    // pressed feedback: slightly darker and 1 px down
    lv_obj_set_style_bg_color(b, lv_color_darken(c(bg), 40), LV_STATE_PRESSED);
    lv_obj_set_style_translate_y(b, 1, LV_STATE_PRESSED);
}

lv_obj_t *button(lv_obj_t *p, const char *text, int x, int y, int w, int h, uint32_t bg, uint32_t fg,
                 lv_event_cb_t cb, void *user, const lv_font_t *font) {
    lv_obj_t *b = lv_button_create(p);
    no_scroll(b);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    style_btn(b, bg, h >= 30 ? 12 : 9);
    // generous touch area for the resistive panel
    lv_obj_set_ext_click_area(b, 4);
    if (text && *text) {
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, text);
        lv_obj_set_style_text_font(l, font ? font : F14, 0);
        lv_obj_set_style_text_color(l, c(fg), 0);
        lv_obj_center(l);
    }
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    return b;
}

void clickable(lv_obj_t *o, lv_event_cb_t cb, void *user) {
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(o, 4);
    lv_obj_add_event_cb(o, cb, LV_EVENT_CLICKED, user);
}

lv_obj_t *bar(lv_obj_t *p, int x, int y, int w, int h, uint32_t track, uint32_t fill) {
    lv_obj_t *b = lv_bar_create(p);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_bar_set_range(b, 0, 1000);
    lv_obj_set_style_bg_color(b, c(track), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(b, h / 2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, c(fill), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(b, h / 2, LV_PART_INDICATOR);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
    return b;
}

void bar_set(lv_obj_t *b, int v, uint32_t fill) {
    if (v < 0) v = 0;
    if (v > 1000) v = 1000;
    if (lv_bar_get_value(b) != v) lv_bar_set_value(b, v, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(b, c(fill), LV_PART_INDICATOR);
}

lv_obj_t *bubble(lv_obj_t *p, const char *text, int x, int y, int max_w, uint32_t bg, uint32_t fg, int tail_x,
                 bool tail_down) {
    lv_obj_t *wrap = panel(p, x, y, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_bottom(wrap, tail_down ? 6 : 0, 0);
    lv_obj_set_style_pad_top(wrap, tail_down ? 0 : 6, 0);
    lv_obj_t *b = box(wrap, 0, tail_down ? 0 : 6, LV_SIZE_CONTENT, LV_SIZE_CONTENT, bg, 12);
    lv_obj_set_style_pad_hor(b, 10, 0);
    lv_obj_set_style_pad_ver(b, 5, 0);
    lv_obj_t *l = label(b, text, F14, fg);
    lv_obj_set_style_max_width(l, max_w - 20, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    // tail: small rotated square looks like a triangle tip
    lv_obj_t *t = box(wrap, tail_x, 0, 10, 10, bg, 2);
    lv_obj_add_flag(t, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_style_transform_rotation(t, 450, 0);
    lv_obj_set_style_transform_pivot_x(t, 5, 0);
    lv_obj_set_style_transform_pivot_y(t, 5, 0);
    lv_obj_update_layout(wrap);
    int bh = lv_obj_get_height(b);
    lv_obj_set_y(t, tail_down ? bh - 6 : 2);
    lv_obj_move_to_index(t, 0);
    lv_obj_set_user_data(wrap, l);
    return wrap;
}

lv_obj_t *line(lv_obj_t *p, const lv_point_precise_t *pts, int n, int width, uint32_t color) {
    lv_obj_t *l = lv_line_create(p);
    lv_line_set_points(l, pts, n);
    lv_obj_set_style_line_width(l, width, 0);
    lv_obj_set_style_line_color(l, c(color), 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    return l;
}

lv_obj_t *arc_shape(lv_obj_t *p, int x, int y, int size, int start, int end, int width, uint32_t color) {
    lv_obj_t *a = lv_arc_create(p);
    lv_obj_set_pos(a, x, y);
    lv_obj_set_size(a, size, size);
    lv_arc_set_bg_angles(a, start, end);
    lv_arc_set_angles(a, start, start);
    lv_obj_set_style_arc_width(a, width, LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, c(color), LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(a, 0, LV_PART_KNOB);
    lv_obj_set_style_pad_all(a, 0, 0);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    no_scroll(a);
    return a;
}

lv_obj_t *icon_tile(lv_obj_t *p, int x, int y, int size, uint32_t color, const char *symbol) {
    lv_obj_t *t = box(p, x, y, size, size, color, size / 3);
    if (symbol) {
        lv_obj_t *l = label(t, symbol, size >= 30 ? &lv_font_montserrat_20 : &lv_font_montserrat_14, col::bg);
        lv_obj_center(l);
    }
    return t;
}

void fade_in(lv_obj_t *o, int ms) {
    lv_obj_fade_in(o, ms, 0);
}

lv_obj_t *pix_icon(lv_obj_t *p, int x, int y, const uint8_t rows[8], int px, uint32_t color) {
    lv_obj_t *wrap = panel(p, x, y, 8 * px, 8 * px);
    for (int r = 0; r < 8; r++) {
        int run = -1;
        for (int b = 0; b <= 8; b++) {
            bool on = b < 8 && ((rows[r] >> (7 - b)) & 1);
            if (on && run < 0) run = b;
            if (!on && run >= 0) {
                box(wrap, run * px, r * px, (b - run) * px, px, color);
                run = -1;
            }
        }
    }
    return wrap;
}

}  // namespace ui

namespace ui {
void Screen::later(std::function<void()> fn) {
    std::shared_ptr<bool> a = alive_;
    defer([a, fn]() {
        if (*a) fn();
    });
}
}  // namespace ui
