// Demo content shared by the scripted simulator and the interactive window.
#include "demo.h"
#include "sim.h"

using namespace clawd;

void demo_data(App &a, int64_t g_base_utc) {
    a.settings.first_run_done = true;
    a.settings.pair_token = "demo";
    a.sys.wifi = true;
    a.sys.bridge = true;
    a.sys.ip = "192.168.1.42";
    a.pet.cookies = 23;
    a.pet.xp = 1240;
    a.pet.food = 72;
    a.pet.mood = 81;
    a.pet.energy = 64;
    a.pet.owned = (1u << 0) | (1u << 1) | (1u << 5) | (1u << 16) | (1u << 18) | (1u << 23);
    a.pet.room_items = (1u << 16) | (1u << 23);
    a.pet.badges = 0x0423;
    a.stats.tokens_total = 3400000;
    a.stats.sessions_total = 148;
    a.stats.streak = 12;
    a.stats.best_streak = 19;
    a.stats.pomodoros_total = 37;
    a.stats.today.tokens = 182000;
    a.stats.today.sessions = 4;
    a.stats.today.xp = 120;
    a.stats.today.day = (int)days_from_civil(2026, 12, 1);
    a.stats.last_active_day = a.stats.today.day;
    a.limits.five_hour = {true, 37, g_base_utc + 3 * 3600 + 12 * 60};
    a.limits.seven_day = {true, 7, g_base_utc + 2 * 86400 + 5 * 3600};
    a.limits.at = g_base_utc;
    a.weather.valid = true;
    a.weather.temp = -2;
    a.weather.feels = -6;
    a.weather.code = 71;
    a.weather.t_min = -5;
    a.weather.t_max = 1;
    a.weather.next_hour = 18;
    a.weather.next_code = 3;
    a.weather.next_temp = -3;
    a.weather.sunrise = g_base_utc - 6 * 3600;
    a.weather.sunset = g_base_utc + 2 * 3600;
    a.weather.at = g_base_utc;
    a.todos = {{1, "Купити ялинку", "18:00", false, 0},
               {2, "Подзвонити мамі", "", true, g_base_utc - 3600},
               {3, "Код-рев'ю PR #42", "11:00", true, g_base_utc - 7200},
               {4, "Спортзал", "19:30", false, 0},
               {5, "Загорнути подарунки", "", false, 0}};
    a.tasks.sid = "s1";
    a.tasks.items = {{"1", "Прочитати протокол", TaskStatus::Completed},
                     {"2", "Написати парсер ICS", TaskStatus::Completed},
                     {"3", "Тести для економіки", TaskStatus::InProgress},
                     {"4", "Екран лімітів", TaskStatus::Pending},
                     {"5", "Симулятор", TaskStatus::Pending}};
    CalEvent e1;
    e1.uid = "e1";
    e1.title = "Стендап з командою";
    e1.location = "Zoom";
    e1.start = g_base_utc + 25 * 60;
    e1.end = e1.start + 900;
    CalEvent e2;
    e2.uid = "e2";
    e2.title = "Йога";
    e2.start = g_base_utc + 5 * 3600;
    e2.end = e2.start + 3600;
    CalEvent e3;
    e3.uid = "e3";
    e3.title = "Новорічний корпоратив";
    e3.location = "Офіс";
    e3.start = g_base_utc + 26 * 3600;
    e3.end = e3.start + 3 * 3600;
    a.cal.events = {e1, e2, e3};
    a.cal.ok = true;
    a.settings.ics_url = "https://calendar.example/basic.ics";
    a.cal.at = g_base_utc;
    a.events = {{EventKind::Done, "clawd-os", "Тести проходять: 20 з 20", g_base_utc - 120},
                {EventKind::Asks, "api-server", "Питає, чи можна оновити залежності", g_base_utc - 900},
                {EventKind::Error, "website", "Збірка впала: не знайдено модуль", g_base_utc - 3600}};
    // wave 2 (D-64…D-69)
    a.session_stats.sid = "s1";
    a.session_stats.project = "clawd-os";
    a.session_stats.mode = ClaudeMode::Normal;
    a.session_stats.tokens_in = 640000;
    a.session_stats.tokens_out = 182000;
    a.session_stats.at = g_base_utc;
    {
        int64_t d8 = g_base_utc - 7 * 3600;  // the demo clock is ~15:00, the day path starts at 8:00
        a.session_stats.day = {{d8 + 1800, d8 + 2 * 3600, 0},     {d8 + 2 * 3600, d8 + 2 * 3600 + 900, 1},
                               {d8 + 2 * 3600 + 900, d8 + 4 * 3600, 0}, {d8 + 4 * 3600, d8 + 5 * 3600, 2},
                               {d8 + 5 * 3600, d8 + 6 * 3600 + 1200, 0}, {d8 + 6 * 3600 + 1200, d8 + 6 * 3600 + 2400, 1},
                               {d8 + 6 * 3600 + 2400, g_base_utc, 0}};
    }
    a.project.valid = true;
    a.project.repo = "clawd-os";
    a.project.branch = "feat/wave-2";
    a.project.dirty = 3;
    a.project.ahead = 2;
    a.project.ci = CiState::Passing;
    a.project.ci_passed = 12;
    a.project.ci_total = 12;
    a.project.pr_number = 42;
    a.project.pr_state = "open";
    a.project.commits = {{"a1f3c9e", "Екран «Сесія»: табличка режиму і смужка дня", "clawd", g_base_utc - 900, 214, 12, 3},
                         {"9bd2210", "Напої: дві склянки і ліміти", "clawd", g_base_utc - 3600, 160, 40, 4},
                         {"77e01ac", "Хрестики-нулики з мінімаксом", "Claude", g_base_utc - 3 * 3600, 320, 8, 2},
                         {"3c4d5e6", "Курси НБУ і CoinGecko", "Claude", g_base_utc - 26 * 3600, 98, 3, 2},
                         {"0f9e8d7", "Протокол: режим, git, CI", "clawd", g_base_utc - 30 * 3600, 60, 1, 1},
                         {"5a5a5a5", "Початок хвилі 2", "clawd", g_base_utc - 50 * 3600, 10, 0, 1}};
    a.project.at = g_base_utc;
    static const float usd[7] = {41.05f, 41.10f, 41.18f, 41.22f, 41.20f, 41.27f, 41.32f};
    static const float eur[7] = {44.90f, 44.85f, 44.70f, 44.62f, 44.66f, 44.58f, 44.51f};
    static const float btc[7] = {91200, 92800, 94100, 93300, 95600, 96400, 97100};
    const float *wk[3] = {usd, eur, btc};
    for (int i = 0; i < 3; i++) {
        a.rates.items[i].valid = true;
        for (int k = 0; k < 7; k++) a.rates.items[i].week[k] = wk[i][k];
        a.rates.items[i].value = wk[i][6];
    }
    a.rates.at = g_base_utc;
    a.drinks.day = a.stats.today.day;
    a.drinks.count[0] = 5;
    a.drinks.count[2] = 2;
    a.pet.badge_day[0] = a.stats.today.day;
    a.pet.badge_day[5] = a.stats.today.day;
    a.stats.today.bugs = 7;
    a.stats.today.pomodoros = 2;
    sim::hal_log.letter =
        "Привіт! Це маленький Clawd — він житиме в тебе на столі, стежитиме за Claude Code і нагадуватиме "
        "про перерви. Бережи його! Твій Таємний Санта";
}
