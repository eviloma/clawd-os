#include "room.h"
#include "theme.h"

namespace ui {

using namespace clawd;

Sky sky_for(const App &app) {
    int h = app.local.hour;
    if (app.weather.valid && app.weather.sunrise && app.weather.sunset) {
        int64_t t = app.now;
        if (t < app.weather.sunrise - 1800 || t > app.weather.sunset + 1800) return Sky::Night;
        if (t < app.weather.sunrise + 1800) return Sky::Dawn;
        if (t > app.weather.sunset - 1800) return Sky::Dusk;
        return Sky::Day;
    }
    if (h < 6 || h >= 20) return Sky::Night;
    if (h < 8) return Sky::Dawn;
    if (h >= 18) return Sky::Dusk;
    return Sky::Day;
}

static void sky_colors(Sky s, WeatherKind k, uint32_t &top, uint32_t &bottom) {
    bool grey = k == WeatherKind::Cloudy || k == WeatherKind::Rain || k == WeatherKind::Drizzle ||
                k == WeatherKind::Storm || k == WeatherKind::Fog || k == WeatherKind::Snow;
    switch (s) {
        case Sky::Night: top = col::crust; bottom = 0x1e2140; break;
        case Sky::Dawn: top = 0x7287fd; bottom = col::peach; break;
        case Sky::Dusk: top = 0x45325a; bottom = col::peach; break;
        default:
            top = grey ? 0x7f849c : 0x6aa8f7;
            bottom = grey ? 0x9399b2 : 0xb4d6fb;
    }
}

void build_window(lv_obj_t *parent, const App &app, int x, int y, int w, int h) {
    lv_obj_t *frame = box(parent, x, y, w, h, col::card2, 10);
    lv_obj_t *glass = box(frame, 4, 4, w - 8, h - 8, col::crust, 7);
    lv_obj_set_style_clip_corner(glass, true, 0);
    int gw = w - 8, gh = h - 8;

    Sky sky = sky_for(app);
    WeatherKind k = app.weather.valid ? weather_kind(app.weather.code) : WeatherKind::Clear;
    Season season = app.season();
    uint32_t top, bottom;
    sky_colors(sky, k, top, bottom);
    lv_obj_set_style_bg_color(glass, c(top), 0);
    lv_obj_set_style_bg_grad_color(glass, c(bottom), 0);
    lv_obj_set_style_bg_grad_dir(glass, LV_GRAD_DIR_VER, 0);

    // celestial body
    bool clear = k == WeatherKind::Clear || k == WeatherKind::PartlyCloudy;
    if (sky == Sky::Night) {
        static const int stars[][2] = {{8, 8}, {30, 18}, {16, 28}, {44, 6}, {36, 34}};
        for (auto &s : stars)
            if (s[0] < gw - 4 && s[1] < gh - 4) box(glass, s[0], s[1], 3, 3, col::white, 2);
        if (clear || !app.weather.valid) {
            // crescent: yellow disc with a sky-coloured bite
            circle(glass, gw - 14, 12, 7, col::yellow);
            circle(glass, gw - 11, 9, 7, top);
        }
    } else if (clear) {
        circle(glass, gw - 14, 13, 8, sky == Sky::Day ? col::yellow : 0xfab387);
    }
    // clouds
    if (k != WeatherKind::Clear && app.weather.valid) {
        uint32_t cc = sky == Sky::Night ? col::surface2 : 0xe6e9ef;
        int cy = k == WeatherKind::PartlyCloudy ? 20 : 10;
        box(glass, 6, cy, 26, 10, cc, 5);
        circle(glass, 16, cy, 7, cc);
        if (k != WeatherKind::PartlyCloudy) {
            box(glass, gw - 34, cy + 4, 28, 10, cc, 5);
            circle(glass, gw - 22, cy + 3, 7, cc);
        }
    }
    // precipitation
    if (k == WeatherKind::Rain || k == WeatherKind::Drizzle || k == WeatherKind::Storm) {
        for (int i = 0; i < 7; i++) box(glass, 5 + i * (gw / 7), 22 + (i % 3) * 6, 2, 7, col::blue, 1);
        if (k == WeatherKind::Storm) box(glass, gw / 2, 18, 3, 14, col::yellow, 1);
    }
    bool snowing = k == WeatherKind::Snow || (season == Season::Winter && !app.weather.valid);
    if (snowing)
        for (int i = 0; i < 9; i++) circle(glass, 5 + (i * 13) % (gw - 6), 6 + (i * 7) % (gh - 12), 2, col::white);
    if (k == WeatherKind::Fog) box(glass, 0, gh / 2 - 4, gw, 10, 0xbac2de, 6, LV_OPA_60);

    // season below the horizon
    switch (season) {
        case Season::Winter: box(glass, 0, gh - 7, gw, 7, col::white); break;
        case Season::Spring:
            box(glass, 0, gh - 5, gw, 5, 0x7fbf7f);
            for (int i = 0; i < 4; i++) circle(glass, 8 + i * 13, gh - 10 - (i % 2) * 4, 3, col::pink);
            break;
        case Season::Summer:
            box(glass, 0, gh - 6, gw, 6, 0x5fae6e);
            box(glass, 10, gh - 18, 4, 12, col::wood);
            circle(glass, 12, gh - 22, 8, 0x40a02b);
            break;
        case Season::Autumn:
            box(glass, 0, gh - 5, gw, 5, 0x9c6b3e);
            for (int i = 0; i < 5; i++) circle(glass, 6 + i * 11, gh - 12 - (i % 3) * 5, 2, i % 2 ? col::peach : col::yellow);
            break;
    }
    // window cross bar
    box(frame, w / 2 - 2, 4, 4, h - 8, col::card2);
    // sill
    box(parent, x - 4, y + h - 2, w + 8, 5, col::surface2, 2);
}

void prop_lamp(lv_obj_t *p, int x, bool lit) {
    box(p, x + 12, 20, 2, 40, col::card2);
    box(p, x, 58, 26, 14, lit ? col::yellow : col::surface2, 7);
    if (lit) box(p, x - 6, 72, 38, 26, col::yellow, 16, LV_OPA_10);
}

void prop_desk_laptop(lv_obj_t *p, int x, int y, bool on, uint32_t scr) {
    box(p, x, y + 24, 70, 8, col::card2, 4);                // desk top
    box(p, x + 6, y + 32, 6, 28, col::card2, 2);            // legs
    box(p, x + 58, y + 32, 6, 28, col::card2, 2);
    lv_obj_t *lid = box(p, x + 14, y, 40, 24, col::surface2, 4);
    if (on) box(lid, 4, 4, 32, 16, scr, 2, LV_OPA_70);
    else box(lid, 4, 4, 32, 16, col::crust, 2);
}

void prop_plant(lv_obj_t *p, int x, int y) {
    circle(p, x + 6, y + 6, 8, 0x40a02b);
    circle(p, x + 16, y + 2, 8, 0x5fae6e);
    circle(p, x + 24, y + 9, 7, 0x40a02b);
    box(p, x + 4, y + 12, 22, 18, 0xc4744f, 5);
}

void prop_tree(lv_obj_t *p, int x, int y, bool lights) {
    box(p, x + 18, y + 52, 8, 10, col::wood, 2);
    box(p, x, y + 36, 44, 18, 0x40a02b, 8);
    box(p, x + 6, y + 20, 32, 18, 0x40a02b, 8);
    box(p, x + 12, y + 6, 20, 16, 0x40a02b, 8);
    circle(p, x + 22, y + 4, 4, col::yellow);
    if (lights) {
        static const int pts[][2] = {{10, 44}, {24, 40}, {36, 46}, {14, 28}, {28, 26}, {20, 14}};
        static const uint32_t cs[] = {col::red, col::yellow, col::blue, col::pink, col::green, col::peach};
        for (int i = 0; i < 6; i++) circle(p, x + pts[i][0], y + pts[i][1], 2, cs[i]);
    }
}

void prop_mug(lv_obj_t *p, int x, int y, uint32_t color) {
    box(p, x, y, 14, 14, color, 3);
    lv_obj_t *h = box(p, x + 12, y + 3, 7, 7, 0, 3, LV_OPA_TRANSP);
    lv_obj_set_style_border_width(h, 2, 0);
    lv_obj_set_style_border_color(h, c(color), 0);
    box(p, x + 4, y - 8, 2, 5, col::muted, 1, LV_OPA_60);
    box(p, x + 8, y - 10, 2, 6, col::muted, 1, LV_OPA_60);
}

void prop_sofa(lv_obj_t *p, int x, int y, int w) {
    box(p, x, y, w, 26, 0x7c5c9c, 10);          // back
    box(p, x - 6, y + 14, w + 12, 22, 0x8f6bb0, 8);  // seat
    box(p, x - 8, y + 10, 14, 26, 0x7c5c9c, 7);  // arm rests
    box(p, x + w - 6, y + 10, 14, 26, 0x7c5c9c, 7);
}

static void furniture(lv_obj_t *p, const App &app, const RoomOpts &o) {
    uint32_t items = app.pet.room_items;
    auto has = [&](int id) { return (items >> id) & 1u; };
    if (has(17)) box(p, 70, o.floor_y + 2, 170, 14, 0x7c5c9c, 7, LV_OPA_70);  // rug under Clawd
    if (has(18)) {  // poster
        lv_obj_t *ps = box(p, 150, 30, 30, 38, col::card, 3);
        box(ps, 4, 4, 22, 16, col::accent, 2);
        box(ps, 4, 24, 22, 3, col::muted, 1);
        box(ps, 4, 30, 14, 3, col::muted, 1);
    }
    if (has(19)) {  // garland
        static const uint32_t cs[] = {col::red, col::yellow, col::green, col::blue, col::pink};
        for (int i = 0; i < 12; i++) circle(p, 60 + i * 14, 24 + (i % 2) * 3, 3, cs[i % 5]);
    }
    if (has(16)) prop_plant(p, 8, o.floor_y - 10);
    if (has(21)) {  // lava lamp
        box(p, 46, o.floor_y - 20, 12, 30, 0x6c3b8f, 6);
        circle(p, 52, o.floor_y - 10, 3, col::peach);
        circle(p, 50, o.floor_y - 2, 2, col::peach);
        box(p, 44, o.floor_y + 8, 16, 6, col::surface2, 2);
    }
    if (has(22)) {  // aquarium on the wall shelf
        lv_obj_t *aq = box(p, 100, 34, 40, 26, 0x1e66f5, 4, LV_OPA_60);
        box(aq, 6, 10, 8, 5, col::peach, 3);
        box(aq, 22, 16, 6, 4, col::yellow, 2);
    }
}

static void decor(lv_obj_t *p, const App &app, const RoomOpts &o) {
    Holiday hd = app.holiday();
    Season s = app.season();
    int fx = 10, fy = o.floor_y;
    bool tree = (app.pet.room_items >> 23) & 1u;
    if (tree && s == Season::Winter) {
        prop_tree(p, fx, fy - 46, true);
        return;
    }
    switch (hd) {
        case Holiday::Halloween:
            circle(p, fx + 16, fy + 6, 14, col::peach);
            box(p, fx + 14, fy - 10, 4, 6, 0x40a02b, 1);
            box(p, fx + 9, fy + 2, 4, 4, col::bg, 1);
            box(p, fx + 19, fy + 2, 4, 4, col::bg, 1);
            return;
        case Holiday::Easter:
            box(p, fx, fy + 4, 34, 14, col::wood, 6);
            circle(p, fx + 8, fy + 2, 6, col::pink);
            circle(p, fx + 18, fy, 6, col::yellow);
            circle(p, fx + 27, fy + 2, 6, col::blue);
            return;
        case Holiday::Valentine:
            circle(p, fx + 10, fy, 8, col::red);
            circle(p, fx + 22, fy, 8, col::red);
            box(p, fx + 9, fy + 2, 14, 12, col::red, 3);
            return;
        case Holiday::Birthday:
            box(p, fx, fy, 36, 18, col::pink, 5);
            box(p, fx, fy, 36, 5, col::white, 3);
            box(p, fx + 16, fy - 12, 4, 12, col::yellow, 1);
            circle(p, fx + 18, fy - 15, 3, col::peach);
            return;
        default:
            break;
    }
    switch (s) {
        case Season::Spring:  // vase with flowers
            box(p, fx + 8, fy, 18, 22, col::blue, 6);
            box(p, fx + 16, fy - 14, 2, 14, 0x40a02b);
            circle(p, fx + 10, fy - 14, 5, col::pink);
            circle(p, fx + 24, fy - 12, 5, col::yellow);
            circle(p, fx + 17, fy - 20, 5, col::white);
            break;
        case Season::Summer:  // fan
            box(p, fx + 15, fy - 4, 4, 22, col::surface2, 2);
            circle(p, fx + 17, fy - 12, 12, col::card2);
            circle(p, fx + 17, fy - 12, 4, col::muted);
            box(p, fx + 5, fy + 16, 24, 6, col::surface2, 3);
            break;
        case Season::Autumn:  // pumpkin
            circle(p, fx + 16, fy + 8, 12, col::peach);
            box(p, fx + 14, fy - 6, 4, 6, 0x40a02b, 1);
            break;
        case Season::Winter:
            prop_tree(p, fx, fy - 46, false);
            break;
    }
}

void build_room(lv_obj_t *parent, const App &app, const RoomOpts &o) {
    lv_obj_set_style_bg_color(parent, c(col::bg), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    // floor
    box(parent, 0, o.floor_y, W, H - o.floor_y, col::floor);
    box(parent, 0, o.floor_y, W, 2, col::card, 0);
    if (o.window) build_window(parent, app, o.win_x, o.win_y, o.win_w, o.win_h);
    if (o.lamp) prop_lamp(parent, 22, sky_for(app) == Sky::Night || sky_for(app) == Sky::Dusk);
    if (o.furniture) furniture(parent, app, o);
    if (o.decor) decor(parent, app, o);
}

}  // namespace ui
