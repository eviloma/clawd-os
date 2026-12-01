#include "stress.h"
#include <string>
#include "sim.h"

using namespace clawd;

void data_empty(App &a) {
    a.events.clear();
    a.unread_events = 0;
    a.todos.clear();
    a.alarms.clear();
    a.tasks = ClaudeTasks{};
    a.cal = Calendar{};
    a.settings.ics_url.clear();
    a.media = Media{};
    a.pc = PcStats{};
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
    a.sys.time_valid = false;
    a.sys.wifi = false;
    a.sys.ap_mode = true;
    a.sys.bridge = false;
    a.sys.sd = false;
    sim::hal_log.photos.clear();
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
    a.sys.sd = true;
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
    a.alarms.clear();
    for (int i = 0; i < 6; i++) a.alarms.push_back({(uint8_t)(i + 1), 23, 59, (uint8_t)(i * 21 % 128), i % 2 == 0, "Дуже важливий ранковий підйом"});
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
    a.media.state = MediaState::Playing;
    a.media.title = "Неймовірно довга назва композиції, що не влізе в рядок";
    a.media.artist = "Оркестр імені всіх композиторів світу";
    a.media.pos = 3599;
    a.media.dur = 5999;
    a.media.at = now;
    a.pc = {true, 100, 105, 100, 99, 100, "chrome.exe — дуже довгий процес", now};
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
    a.settings.focus_min = 90;
    a.settings.short_break_min = 30;
    sim::hal_log.photos = {"S:/clawd/photos/mountains.jpg"};
    a.touch();
}
