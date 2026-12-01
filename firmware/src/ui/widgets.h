// Small composite widgets shared by several screens.
#pragma once
#include <lvgl.h>
#include <string>
#include "core/pet.h"

namespace ui {

// Head-only Clawd (40×30 in the limits mockup) with simple eyes.
lv_obj_t *mini_clawd(lv_obj_t *parent, int x, int y, int w, int h, clawd::Emotion e, bool sweat = false);
// Header title at the top-left under the status bar.
lv_obj_t *title(lv_obj_t *parent, const char *text, int y = 22);
// Rounded tab pill row; returns the container. `active` index is highlighted.
lv_obj_t *tabs(lv_obj_t *parent, int x, int y, const char *const *names, int n, int active, lv_event_cb_t cb,
               void *user);
// Speech bubble whose text can be changed later via bubble_set().
void bubble_set(lv_obj_t *bubble, const std::string &text);
// Need meter (icon + %), used by care.
lv_obj_t *need_meter(lv_obj_t *parent, int x, int y, const char *name, int value, uint32_t color);
// Empty-state block: icon tile + title + hint.
void empty_state(lv_obj_t *parent, int y, const char *title, const char *hint);
// Cookie counter pill: "🍪 12" drawn with a CSS-like cookie (no emoji on device).
lv_obj_t *cookie_pill(lv_obj_t *parent, int x, int y, unsigned n);
lv_obj_t *cookie_icon(lv_obj_t *parent, int x, int y, int d);
// Pictogram of a wardrobe / room item (catalogue id), 36×26 px.
lv_obj_t *item_icon(lv_obj_t *parent, int id, int x, int y);

}  // namespace ui
