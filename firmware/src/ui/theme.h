// Palette M1 (D-07), fonts and small widget helpers shared by all screens.
#pragma once
#include <lvgl.h>
#include <functional>
#include <string>

namespace ui {

namespace col {
constexpr uint32_t bg = 0x1e1e2e;
constexpr uint32_t card = 0x313244;
constexpr uint32_t card2 = 0x45475a;
constexpr uint32_t clawd = 0xd97757;
constexpr uint32_t accent = 0xcba6f7;
constexpr uint32_t ink = 0xcdd6f4;
constexpr uint32_t muted = 0xa6adc8;
constexpr uint32_t green = 0xa6e3a1;
constexpr uint32_t yellow = 0xf9e2af;
constexpr uint32_t red = 0xf38ba8;
constexpr uint32_t floor = 0x181825;
constexpr uint32_t teal = 0x94e2d5;
constexpr uint32_t blue = 0x89b4fa;
constexpr uint32_t pink = 0xf5c2e7;
constexpr uint32_t peach = 0xfab387;
constexpr uint32_t crust = 0x11111b;
constexpr uint32_t surface2 = 0x585b70;
constexpr uint32_t paper = 0xf5e0c3;   // sign / letter
constexpr uint32_t brown = 0x6b4f3a;   // text on paper, wood
constexpr uint32_t wood = 0x8a6a4f;
constexpr uint32_t white = 0xffffff;
}  // namespace col

inline lv_color_t c(uint32_t hex) { return lv_color_hex(hex); }

// Fonts: Nunito 800/900 with Cyrillic (D-06), Caveat for handwriting.
extern const lv_font_t *const F12;
extern const lv_font_t *const F14;
extern const lv_font_t *const F16;
extern const lv_font_t *const F20;
extern const lv_font_t *const F30;  // digits, % ° and lowercase letters only
extern const lv_font_t *const F54;  // digits and ':' only
extern const lv_font_t *const HAND;

constexpr int W = 320, H = 240;
constexpr int SB_H = 20;  // status bar height

// ---- building blocks (all objects are non-scrollable, no default styles)
lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius = 0,
              lv_opa_t opa = LV_OPA_COVER);
lv_obj_t *circle(lv_obj_t *parent, int cx, int cy, int r, uint32_t color, lv_opa_t opa = LV_OPA_COVER);
lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h);  // transparent container
lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color, int x = 0,
                int y = 0);
lv_obj_t *label_box(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color, int x, int y,
                    int w, lv_text_align_t align = LV_TEXT_ALIGN_LEFT, bool wrap = false);
void set_text(lv_obj_t *label, const std::string &s);  // only when changed
lv_obj_t *button(lv_obj_t *parent, const char *text, int x, int y, int w, int h, uint32_t bg, uint32_t fg,
                 lv_event_cb_t cb, void *user = nullptr, const lv_font_t *font = nullptr);
lv_obj_t *bar(lv_obj_t *parent, int x, int y, int w, int h, uint32_t track, uint32_t fill);
void bar_set(lv_obj_t *bar, int value, uint32_t fill);  // 0..1000
lv_obj_t *bubble(lv_obj_t *parent, const char *text, int x, int y, int max_w, uint32_t bg = col::card,
                 uint32_t fg = col::ink, int tail_x = 18, bool tail_down = true);
lv_obj_t *line(lv_obj_t *parent, const lv_point_precise_t *pts, int n, int width, uint32_t color);
lv_obj_t *arc_shape(lv_obj_t *parent, int x, int y, int size, int start, int end, int width, uint32_t color);
lv_obj_t *icon_tile(lv_obj_t *parent, int x, int y, int size, uint32_t color, const char *symbol);
void no_scroll(lv_obj_t *o);
void clickable(lv_obj_t *o, lv_event_cb_t cb, void *user);
void fade_in(lv_obj_t *o, int ms = 180);
// Pixel-grid icon (8×8 bits per row, MSB left) — small UI pictograms.
lv_obj_t *pix_icon(lv_obj_t *parent, int x, int y, const uint8_t rows[8], int px, uint32_t color);

// Run after the current event finishes — for callbacks that rebuild the
// container holding the object that fired the event.
void defer(std::function<void()> fn);

// Whether `text` fits in `width` px on one line.
bool fits(const lv_font_t *font, const char *text, int width);
// Marks a label that shows text typed by a person (to-do titles, events…):
// cutting it with "…" is expected; the simulator's UI lint flags any other cut.
inline lv_obj_t *user_text(lv_obj_t *label) {
    lv_obj_add_flag(label, LV_OBJ_FLAG_USER_1);
    return label;
}

void init_theme();

}  // namespace ui
