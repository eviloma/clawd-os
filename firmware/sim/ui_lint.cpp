#include "ui_lint.h"
#include <src/core/lv_obj_private.h>
#include <src/misc/lv_area_private.h>
#include <src/misc/lv_text_private.h>
#include <src/widgets/label/lv_label_private.h>
#include <stdio.h>
#include <set>

namespace lint {

static std::vector<Issue> g_all;
static std::set<std::string> g_seen;

static const int kMinTouch = 36;  // design-spec §1: minimum finger target

static bool visible(lv_obj_t *o) {
    for (lv_obj_t *p = o; p; p = lv_obj_get_parent(p)) {
        if (lv_obj_has_flag(p, LV_OBJ_FLAG_USER_2)) return false;  // toast: floats over everything briefly
        if (lv_obj_has_flag(p, LV_OBJ_FLAG_HIDDEN)) return false;
        if (lv_obj_get_style_opa(p, 0) < 10) return false;
    }
    return true;
}

static bool inside_scrollable(lv_obj_t *o) {
    for (lv_obj_t *p = lv_obj_get_parent(o); p; p = lv_obj_get_parent(p))
        if (lv_obj_has_flag(p, LV_OBJ_FLAG_SCROLLABLE) &&
            (lv_obj_get_scroll_bottom(p) > 0 || lv_obj_get_scroll_top(p) > 0 || lv_obj_get_scroll_right(p) > 0))
            return true;
    return false;
}

static bool is_ancestor(lv_obj_t *a, lv_obj_t *b) {
    for (lv_obj_t *p = lv_obj_get_parent(b); p; p = lv_obj_get_parent(p))
        if (p == a) return true;
    return false;
}

static bool any_parent_transformed(lv_obj_t *o) {
    for (lv_obj_t *p = o; p; p = lv_obj_get_parent(p))
        if (lv_obj_get_style_transform_rotation(p, 0) != 0 || lv_obj_get_style_translate_y(p, 0) != 0 ||
            lv_obj_get_style_translate_x(p, 0) != 0)
            return true;
    return false;
}

// The part of `o` that can actually be seen: clipped by every ancestor that
// does not let children overflow, and by the screen.
static bool clip_area(lv_obj_t *o, lv_area_t &out) {
    lv_obj_get_coords(o, &out);
    for (lv_obj_t *p = lv_obj_get_parent(o); p; p = lv_obj_get_parent(p)) {
        if (lv_obj_has_flag(p, LV_OBJ_FLAG_OVERFLOW_VISIBLE)) continue;
        lv_area_t pa;
        lv_obj_get_coords(p, &pa);
        if (!_lv_area_intersect(&out, &out, &pa)) return false;
    }
    lv_area_t scr = {0, 0, 319, 239};
    return _lv_area_intersect(&out, &out, &scr);
}

// Area covered by the label's text (not the whole label box).
static lv_area_t text_box(lv_obj_t *l, lv_point_t *size_out) {
    lv_area_t a;
    lv_obj_get_content_coords(l, &a);
    const char *t = lv_label_get_text(l);
    const lv_font_t *f = lv_obj_get_style_text_font(l, 0);
    lv_point_t sz;
    int32_t maxw = lv_label_get_long_mode(l) == LV_LABEL_LONG_WRAP ? lv_area_get_width(&a) : LV_COORD_MAX;
    lv_text_get_size(&sz, t, f, lv_obj_get_style_text_letter_space(l, 0), lv_obj_get_style_text_line_space(l, 0), maxw,
                     LV_TEXT_FLAG_NONE);
    if (size_out) *size_out = sz;
    int32_t w = lv_area_get_width(&a);
    lv_text_align_t al = lv_obj_get_style_text_align(l, 0);
    int32_t tw = sz.x < w ? sz.x : w;
    int32_t x1 = a.x1;
    if (al == LV_TEXT_ALIGN_CENTER) x1 = a.x1 + (w - tw) / 2;
    else if (al == LV_TEXT_ALIGN_RIGHT) x1 = a.x2 - tw + 1;
    lv_area_t r = {x1, a.y1, x1 + tw - 1, a.y1 + sz.y - 1};
    return r;
}

static void collect(lv_obj_t *o, std::vector<lv_obj_t *> &out) {
    out.push_back(o);
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) collect(lv_obj_get_child(o, i), out);
}

static std::string short_text(lv_obj_t *l) {
    std::string s = lv_label_get_text(l);
    for (auto &c : s)
        if (c == '\n') c = ' ';
    if (s.size() > 40) s = s.substr(0, 40) + "…";
    return "\"" + s + "\"";
}

static std::string first_text(lv_obj_t *o) {
    if (lv_obj_check_type(o, &lv_label_class)) return lv_label_get_text(o);
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) {
        std::string t = first_text(lv_obj_get_child(o, i));
        if (!t.empty()) return t;
    }
    return "";
}

static std::string where(lv_obj_t *o) {
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    char b[64];
    snprintf(b, sizeof b, " @%d,%d %dx%d", (int)a.x1, (int)a.y1, (int)lv_area_get_width(&a), (int)lv_area_get_height(&a));
    std::string t = first_text(o);
    if (t.size() > 24) t = t.substr(0, 24);
    return std::string(b) + (t.empty() ? "" : " [" + t + "]");
}

static void add(std::vector<Issue> &out, const std::string &screen, const char *kind, const std::string &detail) {
    std::string key = screen + "|" + kind + "|" + detail;
    if (!g_seen.insert(key).second) return;
    Issue i{screen, kind, detail};
    out.push_back(i);
    g_all.push_back(i);
}

static void check_layer(lv_obj_t *layer, const std::string &screen, std::vector<Issue> &out) {
    std::vector<lv_obj_t *> objs;
    collect(layer, objs);
    std::vector<lv_obj_t *> labels, clicks;
    for (lv_obj_t *o : objs) {
        if (o == layer || !visible(o)) continue;
        if (lv_obj_check_type(o, &lv_label_class)) {
            if (lv_label_get_text(o)[0]) labels.push_back(o);
        } else if (lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) && !lv_obj_check_type(o, &lv_obj_class)) {
            clicks.push_back(o);  // buttons, sliders, switches, rollers
        } else if (lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) && lv_obj_get_child_count(o) > 0 &&
                   lv_obj_get_parent(o) != layer && lv_obj_get_width(o) < 300) {
            clicks.push_back(o);  // tappable cards / rows / tiles
        }
        // a list with more content than room must be scrollable from anywhere in it
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) && lv_obj_get_scroll_bottom(o) > 2 &&
            !lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE))
            add(out, screen, "list-not-scrollable", where(o));
    }

    for (lv_obj_t *l : labels) {
        bool scrolled = inside_scrollable(l);
        const lv_font_t *f = lv_obj_get_style_text_font(l, 0);
        // 1) glyphs the font (and its fallback) does not have
        const char *t = lv_label_get_text(l);
        uint32_t i = 0;
        while (t[i]) {
            uint32_t cp = lv_text_encoded_next(t, &i);
            if (cp == '\n' || cp == ' ' || cp == 0) continue;
            lv_font_glyph_dsc_t g;
            if (!lv_font_get_glyph_dsc(f, &g, cp, 0)) {
                char b[16];
                snprintf(b, sizeof b, "U+%04X", (unsigned)cp);
                add(out, screen, "missing-glyph", std::string(b) + " in " + short_text(l));
            }
        }
        // 2) LVGL had to cut a single-line label with "..."
        lv_point_t sz;
        lv_area_t tb = text_box(l, &sz);
        lv_area_t ca;
        lv_obj_get_content_coords(l, &ca);
        // (a multi-line label with "…" is a deliberate clamp of user text, not a layout bug)
        bool clamp = lv_area_get_height(&ca) > lv_font_get_line_height(f) * 3 / 2;
        // LVGL already replaced the tail with "..." (dot_end = real length). Numbers, times and
        // short system strings must never be cut; long user texts (titles, notes) may be.
        bool cut = ((lv_label_t *)l)->dot_end != 0xFFFFFFFF;
        if (lv_label_get_long_mode(l) == LV_LABEL_LONG_DOT && !clamp && cut && !lv_obj_has_flag(l, LV_OBJ_FLAG_USER_1))
            add(out, screen, "text-cut-dots", short_text(l) + where(l));
        if (lv_label_get_long_mode(l) == LV_LABEL_LONG_WRAP && sz.y > lv_area_get_height(&ca) + 2 &&
            lv_obj_get_style_height(l, 0) != LV_SIZE_CONTENT)
            add(out, screen, "text-overflows-height", short_text(l) + where(l));
        // 3) text clipped by a parent or by the screen edge
        if (!scrolled && !any_parent_transformed(l)) {
            lv_area_t vis = tb;
            lv_area_t clip;
            if (!clip_area(l, clip)) {
                add(out, screen, "text-invisible", short_text(l) + where(l));
            } else if (_lv_area_intersect(&vis, &tb, &clip)) {
                int lost = (int)(lv_area_get_size(&tb) - lv_area_get_size(&vis));
                if (lost > (int)lv_area_get_size(&tb) / 20 && lost > 20)
                    add(out, screen, "text-clipped", short_text(l) + where(l));
            }
        }
    }
    // 4) text on text
    for (size_t a = 0; a < labels.size(); a++)
        for (size_t b = a + 1; b < labels.size(); b++) {
            lv_obj_t *la = labels[a], *lb = labels[b];
            if (inside_scrollable(la) || inside_scrollable(lb)) continue;
            if (any_parent_transformed(la) || any_parent_transformed(lb)) continue;
            lv_area_t ta = text_box(la, nullptr), tbb = text_box(lb, nullptr), x;
            if (_lv_area_intersect(&x, &ta, &tbb) && lv_area_get_width(&x) > 0 && lv_area_get_height(&x) > 3)
                add(out, screen, "text-overlap", short_text(la) + " × " + short_text(lb));
            // texts on the same line that almost touch read as one word
            else if (ta.y1 < tbb.y2 && tbb.y1 < ta.y2 && (abs(ta.x2 - tbb.x1) < 3 || abs(tbb.x2 - ta.x1) < 3))
                add(out, screen, "text-touching", short_text(la) + " × " + short_text(lb));
        }
    // 4b) text running under a button / tappable card it does not belong to
    for (lv_obj_t *la : labels) {
        if (inside_scrollable(la) || any_parent_transformed(la)) continue;
        lv_area_t ta = text_box(la, nullptr);
        for (lv_obj_t *o : clicks) {
            if (is_ancestor(o, la) || inside_scrollable(o)) continue;
            lv_area_t ca, x;
            lv_obj_get_coords(o, &ca);
            if (_lv_area_intersect(&x, &ta, &ca) && lv_area_get_width(&x) > 3 && lv_area_get_height(&x) > 3)
                add(out, screen, "text-under-button", short_text(la) + where(o));
        }
    }
    // 5) touch targets: big enough, not hidden under another target
    for (lv_obj_t *o : clicks) {
        if (inside_scrollable(o)) continue;
        int32_t pad = o->spec_attr ? o->spec_attr->ext_click_pad : 0;
        int32_t w = lv_obj_get_width(o) + 2 * pad, h = lv_obj_get_height(o) + 2 * pad;
        if (w < kMinTouch || h < kMinTouch) {
            std::string what = "target";
            if (lv_obj_get_child_count(o) && lv_obj_check_type(lv_obj_get_child(o, 0), &lv_label_class))
                what = short_text(lv_obj_get_child(o, 0));
            char b[48];
            snprintf(b, sizeof b, " %dx%d", (int)w, (int)h);
            add(out, screen, "small-touch-target", what + b + where(o));
        }
    }
    for (size_t a = 0; a < clicks.size(); a++)
        for (size_t b = a + 1; b < clicks.size(); b++) {
            lv_obj_t *oa = clicks[a], *ob = clicks[b];
            if (is_ancestor(oa, ob) || is_ancestor(ob, oa)) continue;
            if (inside_scrollable(oa) || inside_scrollable(ob)) continue;
            lv_area_t aa, bb, x;
            lv_obj_get_coords(oa, &aa);
            lv_obj_get_coords(ob, &bb);
            if (_lv_area_intersect(&x, &aa, &bb) && lv_area_get_width(&x) > 2 && lv_area_get_height(&x) > 2)
                add(out, screen, "touch-overlap", where(oa) + " ×" + where(ob));
        }
}

std::vector<Issue> run(const std::string &screen) {
    std::vector<Issue> out;
    lv_obj_update_layout(lv_screen_active());
    lv_obj_update_layout(lv_layer_top());
    check_layer(lv_screen_active(), screen, out);
    if (lv_obj_get_child_count(lv_layer_top())) check_layer(lv_layer_top(), screen + " (overlay)", out);
    return out;
}

const std::vector<Issue> &all() { return g_all; }

void print_summary() {
    printf("\nUI lint: %d issue(s)\n", (int)g_all.size());
    for (auto &i : g_all) printf("  [%s] %-20s %s\n", i.screen.c_str(), i.kind.c_str(), i.detail.c_str());
}

}  // namespace lint
