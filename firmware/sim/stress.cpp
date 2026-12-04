#include "stress.h"
#include <string>
#include "sim.h"

using namespace clawd;

void data_empty(App &a) {
    a.events.clear();
    a.unread_events = 0;
    a.todos.clear();
    a.tasks = ClaudeTasks{};
    a.cal = Calendar{};
    a.settings.ics_url.clear();
    a.weather = Weather{};
    a.limits = Limits{};
    a.sessions.clear();
    a.perms.clear();
    a.pet.cookies = 0;
    a.pet.xp = 0;
    a.pet.owned = 0;
    a.pet.room_items = 0;
    a.pet.badges = 0;
    a.pet.outfit = -1;
    a.stats = Stats{};
    a.session_stats = SessionStats{};
    a.project = Project{};
    a.rates = Rates{};
    a.drinks = Drinks{};
    for (auto &d : a.pet.badge_day) d = 0;
    a.sys.time_valid = false;
    a.sys.wifi = false;
    a.sys.ap_mode = true;
    a.sys.bridge = false;
    a.touch();
}

void data_extreme(App &a, int64_t now) {
    const std::string long_proj = "very-long-project-name-for-testing-layouts";
    const std::string long_text =
        "Дуже довге повідомлення від Claude Code, яке точно не влізе в один рядок і перевіряє перенесення тексту";
    a.sys.time_valid = true;
    a.sys.wifi = true;
    a.sys.ap_mode = false;
    a.sys.bridge = true;
    a.settings.pair_token = "x";
    a.settings.city = "Кам'янець-Подільський";
    a.settings.ics_url = "https://example.com/very/long/calendar/url/basic.ics";
    a.events.clear();
    for (int i = 0; i < 20; i++)
        a.events.push_back({(EventKind)(i % 5), long_proj, long_text, now - i * 600});
    a.unread_events = 20;
    a.todos.clear();
    for (int i = 0; i < 30; i++)
        a.todos.push_back({(uint16_t)(i + 1), "Купити подарунки для всієї великої родини і друзів №" + std::to_string(i),
                           i % 2 ? "23:59" : "", i % 3 == 0, 0});
    a.tasks.sid = "s1";
    a.tasks.items.clear();
    for (int i = 0; i < 16; i++)
        a.tasks.items.push_back({std::to_string(i), "Переписати весь модуль авторизації з нуля і додати тести №" + std::to_string(i),
                                 i < 5 ? TaskStatus::Completed : i == 5 ? TaskStatus::InProgress : TaskStatus::Pending});
    a.sessions = {{"s1", long_proj, long_text, SessionState::Working, now}};
    a.cal.events.clear();
    for (int i = 0; i < 12; i++) {
        CalEvent e;
        e.uid = "x" + std::to_string(i);
        e.title = "Квартальна стратегічна сесія з планування бюджету відділу №" + std::to_string(i);
        e.location = "Головний офіс, переговорна кімната на п'ятому поверсі";
        e.start = now + 3600 + i * 5400;
        e.end = e.start + 7200;
        e.all_day = i == 3;
        a.cal.events.push_back(e);
    }
    a.cal.ok = true;
    a.cal.at = now;
    a.limits.five_hour = {true, 100, now + 4 * 3600 + 59 * 60};
    a.limits.seven_day = {true, 99, now + 6 * 86400 + 23 * 3600};
    a.limits.at = now;
    a.weather = Weather{};
    a.weather.valid = true;
    a.weather.temp = -38;
    a.weather.code = 99;
    a.weather.next_hour = 23;
    a.weather.next_code = 96;
    a.weather.next_temp = -40;
    a.weather.at = now;
    a.pet.name = "Clawdinator";
    a.pet.cookies = 99999;
    a.pet.xp = 500000;
    a.pet.food = 0;
    a.pet.mood = 0;
    a.pet.energy = 0;
    a.pet.owned = 0xFFFFFFFF;
    a.pet.room_items = 0x00FF0000;
    a.pet.badges = 0xFFFF;
    a.pet.outfit = 7;
    a.pet.game_cookies_today = 10;
    a.stats.tokens_total = 9876543210ULL;
    a.stats.sessions_total = 99999;
    a.stats.streak = 999;
    a.stats.best_streak = 999;
    a.stats.today.xp = 9999;
    a.stats.today.tokens = 4000000;
    // wave 2 (D-64…D-69)
    a.session_stats.sid = "s1";
    a.session_stats.project = long_proj;
    a.session_stats.mode = ClaudeMode::Auto;
    a.session_stats.tokens_in = 98765432100ULL;
    a.session_stats.tokens_out = 1234567890ULL;
    a.session_stats.day.clear();
    for (int i = 0; i < 40; i++) a.session_stats.day.push_back({now - 86400 + i * 1800, now - 86400 + i * 1800 + 1500, (uint8_t)(i % 3)});
    a.session_stats.at = now;
    a.project.valid = true;
    a.project.repo = long_proj;
    a.project.branch = "feature/very-long-branch-name-that-never-ends-1234";
    a.project.dirty = 9999;
    a.project.ahead = 999;
    a.project.ci = CiState::Failing;
    a.project.ci_passed = 999;
    a.project.ci_total = 1000;
    a.project.pr_number = 99999;
    a.project.pr_state = "changes_requested";
    a.project.commits.clear();
    for (int i = 0; i < 20; i++)
        a.project.commits.push_back({"deadbeef" + std::to_string(i), long_text, "Дуже-Довге Ім'я Автора Комітів", now - i * 86400 * 30,
                                     999999, 999999, 9999});
    a.project.at = now;
    for (int i = 0; i < 3; i++) {
        a.rates.items[i].valid = true;
        for (int k = 0; k < 7; k++) a.rates.items[i].week[k] = i == 2 ? 999999.0f - k * 120000 : 999.99f + k;
        a.rates.items[i].value = a.rates.items[i].week[6];
    }
    a.rates.at = now - 86400;
    for (int i = 0; i < kDrinkCount; i++) {
        a.drinks.count[i] = 99;
        a.drinks.goal[i] = 30;
    }
    a.drinks.left = 3;
    a.drinks.right = 2;
    a.drinks.day = (int32_t)(now / 86400);
    for (auto &d : a.pet.badge_day) d = a.stats.today.day;
    a.stats.today.bugs = 65535;
    a.stats.today.pomodoros = 999;
    a.settings.focus_min = 90;
    a.settings.short_break_min = 30;
    a.touch();
}
