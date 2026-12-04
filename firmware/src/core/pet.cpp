#include "pet.h"
#include <stdio.h>

namespace clawd {

static const std::vector<Item> kItems = {
    // outfits: seasonal (free in their season)
    {0, ItemKind::Outfit, "Шапка Санти", 0, 0, (int8_t)Season::Winter},
    {1, ItemKind::Outfit, "Шарф", 8, 0, -1},
    {2, ItemKind::Outfit, "Вінок", 0, 0, (int8_t)Season::Spring},
    {3, ItemKind::Outfit, "Сонячні окуляри", 0, 0, (int8_t)Season::Summer},
    {4, ItemKind::Outfit, "Кашкет з листям", 0, 0, (int8_t)Season::Autumn},
    // outfits: shop
    {5, ItemKind::Outfit, "Бант", 12, 0, -1},
    {6, ItemKind::Outfit, "Навушники", 20, 2, -1},
    {7, ItemKind::Outfit, "Капелюх чарівника", 30, 3, -1},
    {8, ItemKind::Outfit, "Корона", 50, 5, -1},
    {9, ItemKind::Outfit, "Окуляри", 10, 0, -1},
    {10, ItemKind::Outfit, "Метелик", 15, 1, -1},
    // room
    {16, ItemKind::Room, "Рослина", 10, 0, -1},
    {17, ItemKind::Room, "Килим", 15, 0, -1},
    {18, ItemKind::Room, "Постер", 12, 1, -1},
    {19, ItemKind::Room, "Гірлянда", 20, 2, -1},
    {20, ItemKind::Room, "Кавоварка", 25, 2, -1},
    {21, ItemKind::Room, "Лава-лампа", 30, 3, -1},
    {22, ItemKind::Room, "Акваріум", 45, 4, -1},
    {23, ItemKind::Room, "Ялинка", 0, 0, (int8_t)Season::Winter},
};

static const std::vector<Badge> kBadges = {
    {0, "Перша сесія", "Завершити сесію Claude"},
    {1, "Тиждень поспіль", "7 днів з Claude поспіль"},
    {2, "Місяць поспіль", "30 днів поспіль"},
    {3, "Мільйон", "1 млн токенів"},
    {4, "Десять мільйонів", "10 млн токенів"},
    {5, "Фокус ×10", "10 помодоро"},
    {6, "Фокус ×100", "100 помодоро"},
    {7, "Справжня справа", "25 виконаних справ"},
    {8, "Ловець багів", "Зловити 100 багів"},
    {9, "Гравець", "Зіграти 10 ігор"},
    {10, "Нічна сова", "Працювати з 1 до 5 ночі"},
    {11, "Ранній птах", "Почати до 7 ранку"},
    {12, "Модник", "5 речей гардеробу"},
    {13, "Затишок", "4 речі для кімнати"},
    {14, "Рівень 5", "Досягти 5 рівня"},
    {15, "Рівень 10", "Досягти 10 рівня"},
    {16, "Водяник", "7 днів з ціллю води"},
    {17, "Хрестики", "10 перемог у хрестики-нулики"},
};

static const char *const kTitles[] = {
    "Новачок",          "Учень",          "Помічник",        "Кодер",          "Майстер промптів",
    "Архітектор",       "Гуру агентів",   "Повелитель тулів", "Легенда терміналу", "Друг Claude",
    "Мудрий краб",      "Великий Clawd",
};

const std::vector<Item> &item_catalogue() { return kItems; }
const std::vector<Badge> &badge_catalogue() { return kBadges; }

const Item *find_item(int id) {
    for (auto &i : kItems)
        if (i.id == id) return &i;
    return nullptr;
}

uint32_t xp_for_level(int level) { return level <= 1 ? 0 : 50u * level * (level - 1); }

int level_for_xp(uint32_t xp) {
    int l = 1;
    while (l < 99 && xp >= xp_for_level(l + 1)) l++;
    return l;
}

const char *level_title(int level) {
    const int n = sizeof kTitles / sizeof kTitles[0];
    if (level < 1) level = 1;
    return kTitles[(level - 1) < n ? (level - 1) : n - 1];
}

// ------------------------------------------------------------------ needs

void Economy::tick(int64_t now, int local_day, bool night, bool claude_working) {
    roll_day(local_day);
    if (pet_.last_tick == 0 || now < pet_.last_tick) {
        pet_.last_tick = now;
        return;
    }
    int64_t dt = now - pet_.last_tick;
    if (dt < 60) return;  // update once a minute is enough
    if (dt > 3 * 86400) dt = 3 * 86400;
    pet_.last_tick = now;
    float h = dt / 3600.0f;

    if (night && !pet_.sleeping && pet_.energy < 90) pet_.sleeping = true;
    if (pet_.sleeping) {
        pet_.energy = clamp(pet_.energy + 15 * h);
        pet_.food = clamp(pet_.food - 1.5f * h);
        if (!night && pet_.energy >= 99) pet_.sleeping = false;
    } else {
        pet_.food = clamp(pet_.food - 3 * h);
        pet_.energy = clamp(pet_.energy - (claude_working ? 2.5f : 4) * h);
        float m = pet_.food < 20 ? -5 : -2;
        if (claude_working) m += 4;  // Clawd likes working with you
        pet_.mood = clamp(pet_.mood + m * h);
    }
}

Emotion Economy::emotion() const {
    if (pet_.sleeping) return Emotion::Sleep;
    if (pet_.food < 20 || pet_.mood < 25) return Emotion::Sad;
    if (pet_.energy < 20) return Emotion::Tired;
    if (pet_.mood >= 70 && pet_.food >= 40) return Emotion::Happy;
    return Emotion::Normal;
}

bool Economy::feed(std::string *why) {
    if (pet_.cookies == 0) {
        if (why) *why = "Немає печива";
        return false;
    }
    if (pet_.food >= 98) {
        if (why) *why = "Clawd ситий";
        return false;
    }
    pet_.cookies--;
    pet_.food = clamp(pet_.food + 25);
    pet_.mood = clamp(pet_.mood + 3);
    if (pet_.sleeping) pet_.sleeping = false;
    return true;
}

bool Economy::play(std::string *why) {
    if (pet_.energy < 10) {
        if (why) *why = "Clawd надто втомився";
        return false;
    }
    pet_.sleeping = false;
    pet_.mood = clamp(pet_.mood + 15);
    pet_.energy = clamp(pet_.energy - 6);
    pet_.food = clamp(pet_.food - 3);
    return true;
}

void Economy::toggle_sleep() { pet_.sleeping = !pet_.sleeping; }

// ------------------------------------------------------------------ rewards

void Economy::roll_day(int local_day) {
    if (stats_.today.day == local_day) return;
    if (stats_.today.day != 0) {
        stats_.history.push_back(stats_.today);
        while (stats_.history.size() > 30) stats_.history.erase(stats_.history.begin());
        // streak breaks if a full day passed without activity
        if (stats_.last_active_day < local_day - 1) stats_.streak = 0;
    }
    stats_.today = DayStats{};
    stats_.today.day = local_day;
    pet_.game_cookies_today = 0;
}

void Economy::touch_activity(int local_day, int local_hour) {
    roll_day(local_day);
    if (stats_.last_active_day != local_day) {
        stats_.streak = (stats_.last_active_day == local_day - 1) ? stats_.streak + 1 : 1;
        stats_.last_active_day = local_day;
        if (stats_.streak > stats_.best_streak) stats_.best_streak = stats_.streak;
    }
    if (local_hour >= 1 && local_hour < 5) award(10);
    if (local_hour >= 5 && local_hour < 7) award(11);
}

void Economy::add_xp(int xp, int local_day) {
    if (xp <= 0) return;
    roll_day(local_day);
    int before = level();
    pet_.xp += xp;
    stats_.today.xp += xp;
    int after = level();
    if (after > before) {
        char b[64];
        snprintf(b, sizeof b, "Новий рівень %d: %s!", after, level_title(after));
        news.push(b);
        pet_.cookies += 5 * (after - before);
    }
    check_badges();
}

int Economy::on_tokens(uint64_t new_today, int local_day, int local_hour) {
    roll_day(local_day);
    if (new_today <= stats_.today.tokens) return 0;
    uint64_t old = stats_.today.tokens;
    uint64_t delta = new_today - old;
    stats_.today.tokens = (uint32_t)new_today;
    stats_.tokens_total += delta;
    touch_activity(local_day, local_hour);
    int xp = (int)(new_today / 2000 - old / 2000);
    int cookies = (int)(new_today / 25000 - old / 25000);
    pet_.cookies += cookies;
    add_xp(xp, local_day);
    check_badges();
    return xp;
}

int Economy::on_session_end(int local_day, int local_hour) {
    touch_activity(local_day, local_hour);
    stats_.sessions_total++;
    stats_.today.sessions++;
    pet_.cookies += 1;
    add_xp(10, local_day);
    check_badges();
    return 10;
}

int Economy::on_pomodoro(int local_day) {
    roll_day(local_day);
    stats_.pomodoros_total++;
    stats_.today.pomodoros++;
    pet_.cookies += 2;
    pet_.mood = clamp(pet_.mood + 5);
    add_xp(15, local_day);
    check_badges();
    return 15;
}

int Economy::on_todo_done(int local_day) {
    roll_day(local_day);
    stats_.todos_total++;
    stats_.today.todos++;
    pet_.cookies += 1;
    add_xp(5, local_day);
    check_badges();
    return 5;
}

int Economy::on_water_goal(int local_day) {
    roll_day(local_day);
    stats_.water_goal_days++;
    pet_.cookies += 1;
    pet_.mood = clamp(pet_.mood + 3);
    add_xp(5, local_day);
    check_badges();
    return 5;
}

int Economy::on_task_completed() {
    int day = stats_.today.day;
    add_xp(2, day);
    return 2;
}

int Economy::on_game(int earned, int bugs, int local_day) {
    roll_day(local_day);
    stats_.games_total++;
    stats_.bugs_caught += bugs > 0 ? bugs : 0;
    stats_.today.bugs += bugs > 0 ? bugs : 0;
    pet_.mood = clamp(pet_.mood + 10);
    pet_.energy = clamp(pet_.energy - 3);
    int room = 10 - pet_.game_cookies_today;
    if (earned > room) earned = room;
    if (earned < 0) earned = 0;
    pet_.game_cookies_today += earned;
    pet_.cookies += earned;
    check_badges();
    return earned;
}

// ------------------------------------------------------------------ wardrobe

bool Economy::buy(int id, std::string *why) {
    const Item *it = find_item(id);
    if (!it) return false;
    if (owns(id)) {
        if (why) *why = "Вже є";
        return false;
    }
    if (it->price == 0) {
        if (why) *why = "Лише в сезон";
        return false;
    }
    if (it->min_level && level() < it->min_level) {
        if (why) {
            char b[48];
            snprintf(b, sizeof b, "Потрібен рівень %d", it->min_level);
            *why = b;
        }
        return false;
    }
    if (pet_.cookies < it->price) {
        if (why) *why = "Замало печива";
        return false;
    }
    pet_.cookies -= it->price;
    pet_.owned |= 1u << id;
    pet_.seen |= 1u << id;
    if (it->kind == ItemKind::Room) pet_.room_items |= 1u << id;
    check_badges();
    return true;
}

bool Economy::equip(int id) {
    if (id < 0) {
        pet_.outfit = -1;
        return true;
    }
    const Item *it = find_item(id);
    if (!it || !owns(id)) return false;
    mark_seen(id);
    if (it->kind == ItemKind::Outfit) {
        pet_.outfit = pet_.outfit == id ? -1 : (int8_t)id;
    } else {
        pet_.room_items ^= 1u << id;
    }
    return true;
}

void Economy::grant_season(Season s) {
    for (auto &it : kItems) {
        if (it.season == (int8_t)s && !owns(it.id)) {
            pet_.owned |= 1u << it.id;
            if (it.kind == ItemKind::Room) pet_.room_items |= 1u << it.id;
            news.push(std::string("Нова сезонна річ: ") + it.name);
        }
    }
}

// ------------------------------------------------------------------ badges

void Economy::award(int b) {
    if ((pet_.badges >> b) & 1u) return;
    pet_.badges |= 1u << b;
    pet_.badge_day[b] = stats_.today.day;  // for the diary page of that day (D-67)
    for (auto &bd : kBadges)
        if (bd.id == b) news.push(std::string("Бейдж: ") + bd.name);
}

void Economy::check_badges() {
    if (stats_.sessions_total >= 1) award(0);
    if (stats_.streak >= 7) award(1);
    if (stats_.streak >= 30) award(2);
    if (stats_.tokens_total >= 1000000ULL) award(3);
    if (stats_.tokens_total >= 10000000ULL) award(4);
    if (stats_.pomodoros_total >= 10) award(5);
    if (stats_.pomodoros_total >= 100) award(6);
    if (stats_.todos_total >= 25) award(7);
    if (stats_.bugs_caught >= 100) award(8);
    if (stats_.games_total >= 10) award(9);
    int outfits = 0, room = 0;
    for (auto &it : kItems)
        if (owns(it.id)) (it.kind == ItemKind::Outfit ? outfits : room)++;
    if (outfits >= 5) award(12);
    if (room >= 4) award(13);
    if (level() >= 5) award(14);
    if (level() >= 10) award(15);
    if (stats_.water_goal_days >= 7) award(16);
    if (stats_.ttt_wins >= 10) award(17);
}

}  // namespace clawd
