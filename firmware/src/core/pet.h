// Economy (D-20): XP, cookies, needs, levels, wardrobe and badges.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "model.h"

namespace clawd {

enum class Emotion : uint8_t { Normal, Happy, Surprised, Sad, Tired, Sleep, Worried };

enum class ItemKind : uint8_t { Outfit, Room };
enum class Season : uint8_t { Winter, Spring, Summer, Autumn };

struct Item {
    uint8_t id;
    ItemKind kind;
    const char *name;
    uint16_t price;     // cookies, 0 = cannot be bought
    uint8_t min_level;  // 0 = any
    int8_t season;      // -1 = none, else Season index: given for free in that season
};

struct Badge {
    uint8_t id;
    const char *name;
    const char *hint;
};

const std::vector<Item> &item_catalogue();
const Item *find_item(int id);
const std::vector<Badge> &badge_catalogue();

int level_for_xp(uint32_t xp);
uint32_t xp_for_level(int level);  // XP needed to reach `level`
const char *level_title(int level);

// Collects human-readable news ("Новий рівень!", "Бейдж: …") for toasts.
struct News {
    std::vector<std::string> items;
    void push(const std::string &s) { items.push_back(s); }
};

class Economy {
public:
    Economy(Pet &pet, Stats &stats) : pet_(pet), stats_(stats) {}

    // Advance needs to `now`; `night` puts Clawd to sleep, morning wakes him.
    void tick(int64_t now, int local_day, bool night, bool claude_working);

    // Rewards. All return XP gained (cookies are added to the pet).
    int on_tokens(uint64_t new_total_today, int local_day, int local_hour);
    int on_session_end(int local_day, int local_hour);
    int on_pomodoro(int local_day);
    int on_todo_done(int local_day);
    int on_task_completed();
    int on_water_goal(int local_day);  // the water goal of the day reached (D-66)
    // Game finished with a score; returns cookies granted (daily cap 10).
    int on_game(int cookies_earned, int bugs_caught, int local_day);

    // Owner actions. Return false with a reason when not possible.
    bool feed(std::string *why = nullptr);
    bool play(std::string *why = nullptr);
    void toggle_sleep();
    bool buy(int item_id, std::string *why = nullptr);
    bool equip(int item_id);  // outfit or room item toggle; -1 clears outfit

    // Season items appear for free (and marked new) when the season arrives.
    void grant_season(Season s);

    Emotion emotion() const;
    int level() const { return level_for_xp(pet_.xp); }
    bool owns(int item) const { return item >= 0 && item < 32 && (pet_.owned >> item) & 1u; }
    bool is_new(int item) const { return owns(item) && !((pet_.seen >> item) & 1u); }
    void mark_seen(int item) { if (item >= 0 && item < 32) pet_.seen |= 1u << item; }

    // Called on every local-day change (also safe to call repeatedly).
    void roll_day(int local_day);

    News news;

private:
    void add_xp(int xp, int local_day);
    void touch_activity(int local_day, int local_hour);
    void check_badges();
    void award(int badge);
    static float clamp(float v) { return v < 0 ? 0 : (v > 100 ? 100 : v); }

    Pet &pet_;
    Stats &stats_;
};

}  // namespace clawd
