// Clawd's room (D-08): wall, window (time of day, weather, season), floor,
// lamp, furniture bought in the wardrobe and seasonal decor (D-31).
#pragma once
#include <lvgl.h>
#include "core/app.h"

namespace ui {

struct RoomOpts {
    int win_x = 234, win_y = 30, win_w = 64, win_h = 54;  // window outer box
    int floor_y = 170;
    bool lamp = true;
    bool furniture = true;  // bought items (plant, rug, poster…)
    bool decor = true;      // seasonal / holiday decor
    bool window = true;
};

enum class Sky : uint8_t { Night, Dawn, Day, Dusk };
Sky sky_for(const clawd::App &app);

// Builds the room into `parent` (which should be 320×240 or a sub-area).
void build_room(lv_obj_t *parent, const clawd::App &app, const RoomOpts &o = RoomOpts());
// Window only (used by small scenes and the clock screen).
void build_window(lv_obj_t *parent, const clawd::App &app, int x, int y, int w, int h);

// Props reused by several screens.
void prop_desk_laptop(lv_obj_t *parent, int x, int y, bool screen_on, uint32_t screen_col = 0xcba6f7);
void prop_plant(lv_obj_t *parent, int x, int y);
void prop_lamp(lv_obj_t *parent, int x, bool lit);
void prop_tree(lv_obj_t *parent, int x, int y, bool lights);
void prop_mug(lv_obj_t *parent, int x, int y, uint32_t color);
void prop_sofa(lv_obj_t *parent, int x, int y, int w);

}  // namespace ui
