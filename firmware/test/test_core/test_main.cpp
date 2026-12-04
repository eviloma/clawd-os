// Native unit tests for firmware/src/core. Run: pio test -e test
#include <unity.h>
#include <string.h>
#include <string>
#include "core/app.h"
#include "core/clock.h"
#include "core/extras.h"
#include <ctype.h>
#include "core/fmt.h"
#include "core/logic.h"
#include "core/parsers.h"
#include "core/pet.h"

using namespace clawd;

void setUp() {}
void tearDown() {}

// 2026-12-01 12:00:00 UTC
static const int64_t T0 = 1796126400;

// ------------------------------------------------------------ clock
static void test_civil_roundtrip() {
    for (int64_t d = -1000; d < 30000; d += 37) {
        int y, m, dd;
        civil_from_days(d, y, m, dd);
        TEST_ASSERT_EQUAL_INT64(d, days_from_civil(y, m, dd));
    }
    DateTime dt = utc_to_dt(T0);
    TEST_ASSERT_EQUAL(2026, dt.year);
    TEST_ASSERT_EQUAL(12, dt.mon);
    TEST_ASSERT_EQUAL(1, dt.day);
    TEST_ASSERT_EQUAL(12, dt.hour);
    TEST_ASSERT_EQUAL(1, dt.wday);  // Tuesday
}

static void test_kyiv_dst() {
    TzRule tz;
    // winter: UTC+2
    TEST_ASSERT_EQUAL(120, offset_min(T0, tz));
    TEST_ASSERT_EQUAL(14, to_local(T0, tz).hour);
    // 2026-07-01 12:00 UTC -> 15:00 local
    int64_t summer = days_from_civil(2026, 7, 1) * 86400 + 12 * 3600;
    TEST_ASSERT_EQUAL(180, offset_min(summer, tz));
    // switch: 2026-03-29 01:00 UTC
    int64_t sw = days_from_civil(2026, 3, 29) * 86400 + 3600;
    TEST_ASSERT_EQUAL(120, offset_min(sw - 1, tz));
    TEST_ASSERT_EQUAL(180, offset_min(sw, tz));
    // from_local inverse
    int64_t t = from_local(2026, 7, 1, 15, 0, tz);
    TEST_ASSERT_EQUAL_INT64(summer, t);
    TEST_ASSERT_EQUAL_INT64(T0, from_local(2026, 12, 1, 14, 0, tz));
}

// ------------------------------------------------------------ fmt
static void test_plural_and_duration() {
    TEST_ASSERT_EQUAL_STRING("печиво", plural(1, "печиво", "печива", "печив"));
    TEST_ASSERT_EQUAL_STRING("печива", plural(3, "печиво", "печива", "печив"));
    TEST_ASSERT_EQUAL_STRING("печив", plural(11, "печиво", "печива", "печив"));
    TEST_ASSERT_EQUAL_STRING("печиво", plural(21, "печиво", "печива", "печив"));
    TEST_ASSERT_EQUAL_STRING("печив", plural(14, "печиво", "печива", "печив"));
    TEST_ASSERT_EQUAL_STRING("3 год 12 хв", duration_short(3 * 3600 + 12 * 60 + 5).c_str());
    TEST_ASSERT_EQUAL_STRING("45 хв", duration_short(45 * 60).c_str());
    TEST_ASSERT_EQUAL_STRING("2 дн 4 год", duration_short(2 * 86400 + 4 * 3600).c_str());
    TEST_ASSERT_EQUAL_STRING("зараз", in_duration(10).c_str());
    TEST_ASSERT_EQUAL_STRING("12 345", big_number(12345).c_str());
    TEST_ASSERT_EQUAL_STRING("1,2 млн", big_number(1234567).c_str());
    TEST_ASSERT_EQUAL_STRING("9,8 млрд", big_number(9876543210ULL).c_str());
    TEST_ASSERT_EQUAL_STRING("вівторок, 1 грудня", date_long(utc_to_dt(T0)).c_str());
    TEST_ASSERT_EQUAL_STRING("Прив…", utf8_ellipsize("Привіт", 5).c_str());
    TEST_ASSERT_EQUAL_STRING("Привіт", utf8_ellipsize("Привіт", 6).c_str());
    TEST_ASSERT_EQUAL_STRING("хмарно", lower_first("Хмарно").c_str());
    TEST_ASSERT_EQUAL_STRING("ясно", lower_first("Ясно").c_str());
    TEST_ASSERT_EQUAL_STRING("іній", lower_first("Іній").c_str());
    TEST_ASSERT_EQUAL_STRING("мряка", lower_first("Мряка").c_str());
}

// ------------------------------------------------------------ economy
static void test_levels() {
    TEST_ASSERT_EQUAL(1, level_for_xp(0));
    TEST_ASSERT_EQUAL(1, level_for_xp(99));
    TEST_ASSERT_EQUAL(2, level_for_xp(100));
    TEST_ASSERT_EQUAL(3, level_for_xp(300));
    TEST_ASSERT_EQUAL(5, level_for_xp(1000));
    TEST_ASSERT_EQUAL_STRING("Майстер промптів", level_title(5));
}

static void test_economy_rewards() {
    Pet p;
    Stats s;
    Economy e(p, s);
    int day = 20000;
    p.cookies = 0;
    e.on_tokens(5000, day, 12);  // 2 XP
    TEST_ASSERT_EQUAL(2, p.xp);
    e.on_tokens(5000, day, 12);  // no change
    TEST_ASSERT_EQUAL(2, p.xp);
    e.on_tokens(50000, day, 12);  // +23 XP, 2 cookies
    TEST_ASSERT_EQUAL(25, p.xp);
    TEST_ASSERT_EQUAL(2, p.cookies);
    TEST_ASSERT_EQUAL(1, s.streak);
    e.on_session_end(day, 12);
    TEST_ASSERT_TRUE(p.badges & 1u);  // first session badge
    TEST_ASSERT_FALSE(e.news.items.empty());
    // daily game cap
    TEST_ASSERT_EQUAL(8, e.on_game(8, 3, day));
    TEST_ASSERT_EQUAL(2, e.on_game(8, 3, day));
    TEST_ASSERT_EQUAL(0, e.on_game(8, 3, day));
    // next day resets the cap and continues the streak
    e.on_tokens(1000, day + 1, 9);
    TEST_ASSERT_EQUAL(2, s.streak);
    TEST_ASSERT_EQUAL(5, e.on_game(5, 0, day + 1));
    // a skipped day breaks the streak
    e.on_tokens(1000, day + 3, 9);
    TEST_ASSERT_EQUAL(1, s.streak);
}

static void test_economy_needs_and_shop() {
    Pet p;
    Stats s;
    Economy e(p, s);
    p.cookies = 1;
    p.food = 50;
    TEST_ASSERT_TRUE(e.feed());
    TEST_ASSERT_EQUAL(0, p.cookies);
    std::string why;
    TEST_ASSERT_FALSE(e.feed(&why));
    TEST_ASSERT_EQUAL_STRING("Немає печива", why.c_str());
    // needs decay over 10 h awake
    p.food = 80;
    p.mood = 80;
    p.energy = 80;
    p.last_tick = T0;
    e.tick(T0 + 10 * 3600, 20000, false, false);
    TEST_ASSERT_FLOAT_WITHIN(0.5, 50, p.food);
    TEST_ASSERT_FLOAT_WITHIN(0.5, 40, p.energy);
    // night puts him to sleep; sleeping restores energy
    e.tick(T0 + 11 * 3600, 20000, true, false);
    TEST_ASSERT_TRUE(p.sleeping);
    TEST_ASSERT_EQUAL(Emotion::Sleep, e.emotion());
    // shop
    p.cookies = 100;
    TEST_ASSERT_FALSE(e.buy(8, &why));  // crown needs level 5
    TEST_ASSERT_EQUAL_STRING("Потрібен рівень 5", why.c_str());
    TEST_ASSERT_TRUE(e.buy(5));
    TEST_ASSERT_EQUAL(88, p.cookies);
    TEST_ASSERT_FALSE(e.buy(0, &why));  // seasonal
    TEST_ASSERT_TRUE(e.equip(5));
    TEST_ASSERT_EQUAL(5, p.outfit);
    TEST_ASSERT_TRUE(e.equip(5));  // toggle off
    TEST_ASSERT_EQUAL(-1, p.outfit);
}

static void test_outfit_priority() {
    Pet p;
    Stats s;
    Economy e(p, s);
    e.grant_season(Season::Winter);
    TEST_ASSERT_TRUE(e.owns(0));
    TEST_ASSERT_TRUE(e.is_new(0));
    TEST_ASSERT_EQUAL(0, effective_outfit(p, Season::Winter, nullptr));  // season decides
    p.owned |= 1u << 5;
    p.outfit = 5;
    TEST_ASSERT_EQUAL(5, effective_outfit(p, Season::Winter, nullptr));  // owner wins (D-32)
}

// ------------------------------------------------------------ logic
static void test_pomodoro() {
    Settings st;
    Pomodoro pm;
    pm.start_focus(T0, st);
    TEST_ASSERT_EQUAL(25 * 60, pm.left(T0));
    pm.toggle_pause(T0 + 60);
    TEST_ASSERT_EQUAL(24 * 60, pm.left(T0 + 600));
    pm.toggle_pause(T0 + 600);
    TEST_ASSERT_EQUAL(FocusPhase::Idle, pm.update(T0 + 600 + 24 * 60 - 1, st));
    TEST_ASSERT_EQUAL(FocusPhase::Focus, pm.update(T0 + 600 + 24 * 60, st));
    TEST_ASSERT_EQUAL(FocusPhase::ShortBreak, pm.phase);
    // after 4 focus blocks comes the long break
    pm.done_in_cycle = 4;
    pm.start_break(T0, st);
    TEST_ASSERT_EQUAL(FocusPhase::LongBreak, pm.phase);
    TEST_ASSERT_EQUAL(15 * 60, pm.length);
}

static void test_limits() {
    LimitWindow w;
    w.valid = true;
    w.pct = 42;
    w.resets_at = T0 + 3 * 3600 + 12 * 60;  // 5h window, 1h48m elapsed
    TEST_ASSERT_FLOAT_WITHIN(0.01, 0.36, limit_pace(w, T0, 5 * 3600));
    TEST_ASSERT_EQUAL(Level::Ok, limit_level(79));
    TEST_ASSERT_EQUAL(Level::Warn, limit_level(80));
    TEST_ASSERT_EQUAL(Level::Danger, limit_level(90));
    TzRule tz;
    TEST_ASSERT_EQUAL_STRING("скидання о 17:12 · через 3 год 12 хв", limit_reset_text(w, T0, tz, false).c_str());
}

static void test_seasons_and_holidays() {
    Settings s;
    DateTime d;
    d.year = 2026;
    d.mon = 12;
    d.day = 25;
    TEST_ASSERT_EQUAL(Season::Winter, season_for(d));
    TEST_ASSERT_EQUAL(Holiday::Christmas, holiday_for(d, s));
    d.mon = 1;
    d.day = 1;
    TEST_ASSERT_EQUAL(Holiday::NewYear, holiday_for(d, s));
    int m, dd;
    easter_date(2027, m, dd);  // Orthodox Easter 2027: May 2
    TEST_ASSERT_EQUAL(5, m);
    TEST_ASSERT_EQUAL(2, dd);
    easter_date(2026, m, dd);  // April 12
    TEST_ASSERT_EQUAL(4, m);
    TEST_ASSERT_EQUAL(12, dd);
    s.birthday_day = 3;
    s.birthday_mon = 3;
    d.mon = 3;
    d.day = 3;
    TEST_ASSERT_EQUAL(Holiday::Birthday, holiday_for(d, s));
}

static void test_weather_text() {
    Weather w;
    w.valid = true;
    w.code = 61;
    TEST_ASSERT_EQUAL_STRING("Невеликий дощ", weather_text(61));
    TEST_ASSERT_EQUAL_STRING("Бери парасольку!", weather_advice(w));
    w.code = 0;
    w.temp = -12;
    TEST_ASSERT_EQUAL_STRING("Дуже холодно, шарф!", weather_advice(w));
}

// ------------------------------------------------------------ parsers
static void test_ics() {
    const char *ics =
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n"
        "BEGIN:VEVENT\r\nUID:a1\r\nSUMMARY:Стендап з команд\r\n ою\r\nLOCATION:Zoom\r\n"
        "DTSTART:20261201T130000Z\r\nDTEND:20261201T131500Z\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:a2\r\nSUMMARY:Старе\r\nDTSTART:20261101T100000Z\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:a3\r\nSUMMARY:Йога\r\nDTSTART;TZID=Europe/Kyiv:20261124T190000\r\n"
        "DURATION:PT1H\r\nRRULE:FREQ=WEEKLY;BYDAY=TU,TH\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:a4\r\nSUMMARY:Відпустка\\, ура\r\nDTSTART;VALUE=DATE:20261202\r\nEND:VEVENT\r\n"
        "END:VCALENDAR\r\n";
    TzRule tz;
    IcsParser p(T0, T0 + 2 * 86400, tz);
    // feed in awkward chunks
    size_t n = strlen(ics);
    for (size_t i = 0; i < n; i += 7) p.feed(ics + i, (i + 7 < n) ? 7 : n - i);
    p.finish();
    auto &ev = p.events();
    TEST_ASSERT_EQUAL(3, (int)ev.size());
    TEST_ASSERT_EQUAL_STRING("Стендап з командою", ev[0].title.c_str());
    TEST_ASSERT_EQUAL_STRING("Zoom", ev[0].location.c_str());
    TEST_ASSERT_EQUAL_STRING("Йога", ev[1].title.c_str());  // Tue 1 Dec 19:00 local
    TEST_ASSERT_EQUAL_INT64(from_local(2026, 12, 1, 19, 0, tz), ev[1].start);
    TEST_ASSERT_EQUAL_STRING("Відпустка, ура", ev[2].title.c_str());
    TEST_ASSERT_TRUE(ev[2].all_day);
}

static void test_open_meteo() {
    const char *js =
        "{\"utc_offset_seconds\":7200,\"current\":{\"temperature_2m\":3.4,\"apparent_temperature\":-1,"
        "\"weather_code\":3,\"wind_speed_10m\":12,\"is_day\":1},"
        "\"hourly\":{\"time\":[1796126400,1796130000,1796133600,1796137200],"
        "\"temperature_2m\":[3,3,2,1],\"weather_code\":[3,3,61,61]},"
        "\"daily\":{\"temperature_2m_max\":[5],\"temperature_2m_min\":[-1],\"sunrise\":[1796111000],"
        "\"sunset\":[1796141000]}}";
    Weather w;
    TEST_ASSERT_TRUE(parse_open_meteo(js, strlen(js), T0 + 100, w));
    TEST_ASSERT_FLOAT_WITHIN(0.01, 3.4, w.temp);
    TEST_ASSERT_EQUAL(3, w.code);
    TEST_ASSERT_EQUAL(61, w.next_code);   // rain coming
    TEST_ASSERT_EQUAL(16, w.next_hour);   // 14:00 UTC + 2h
}

// ------------------------------------------------------------ app / protocol
struct Harness {
    App app;
    std::vector<std::string> sent;
    Harness() {
        app.send = [this](const std::string &s) { sent.push_back(s); };
        uint32_t seed = 1;
        app.rand32 = [seed]() mutable { seed = seed * 1103515245u + 12345u; return seed >> 4; };
        app.set_time(T0, true);
        app.tick();
    }
    LinkResult msg(const char *j, bool authed = true) {
        std::string r;
        last_reply.clear();
        LinkResult res = app.on_link(j, strlen(j), authed, r);
        last_reply = r;
        return res;
    }
    std::string last_reply;
};

static void test_pairing_and_auth() {
    Harness h;
    TEST_ASSERT_EQUAL(LinkResult::Ignored, h.msg(R"({"t":"limits"})", false));
    TEST_ASSERT_EQUAL(LinkResult::Rejected, h.msg(R"({"t":"hello","token":"x"})", false));
    h.msg(R"({"t":"pair_start"})", false);
    TEST_ASSERT_EQUAL(6, (int)h.app.sys.pair_code.size());
    TEST_ASSERT_EQUAL(LinkResult::Rejected, h.msg(R"({"t":"pair","code":"000000x"})", false));
    std::string pj = R"({"t":"pair","name":"DESKTOP","code":")" + h.app.sys.pair_code + "\"}";
    TEST_ASSERT_EQUAL(LinkResult::Authed, h.msg(pj.c_str(), false));
    TEST_ASSERT_TRUE(h.last_reply.find("paired") != std::string::npos);
    TEST_ASSERT_TRUE(h.app.sys.pair_code.empty());
    std::string hello = R"({"t":"hello","token":")" + h.app.settings.pair_token + "\"}";
    TEST_ASSERT_EQUAL(LinkResult::Authed, h.msg(hello.c_str(), false));
    TEST_ASSERT_TRUE(h.last_reply.find("welcome") != std::string::npos);
}

static void test_protocol_flow() {
    Harness h;
    h.msg(R"({"t":"limits","five_hour":{"pct":42,"resets_at":1796138000},"seven_day":{"pct":61,"resets_at":1796500000}})");
    TEST_ASSERT_TRUE(h.app.limits.five_hour.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.1, 61, h.app.limits.seven_day.pct);
    h.msg(R"({"t":"session","sid":"s1","project":"clawd-os","state":"working","activity":"Пишу тести"})");
    TEST_ASSERT_TRUE(h.app.claude_working());
    TEST_ASSERT_EQUAL_STRING("Пишу тести", h.app.active_session()->activity.c_str());
    h.msg(R"({"t":"perm_request","id":"p1","sid":"s1","project":"clawd-os","tool":"Bash","summary":"npm test"})");
    h.msg(R"({"t":"perm_request","id":"p1","sid":"s1","project":"clawd-os","tool":"Bash","summary":"npm test"})");
    TEST_ASSERT_EQUAL(1, (int)h.app.perms.size());
    h.msg(R"({"t":"perm_request","id":"p9","summary":"ls"})");
    h.app.perm_answer(h.app.perms.front().id, "allow");  // reference into the queue (as the UI does)
    TEST_ASSERT_TRUE(h.sent.back().find("\"id\":\"p1\"") != std::string::npos);
    TEST_ASSERT_EQUAL_STRING("p9", h.app.perms.front().id.c_str());
    h.app.perm_answer("p9", "deny");
    TEST_ASSERT_EQUAL(0, (int)h.app.perms.size());
    TEST_ASSERT_TRUE(h.sent.back().find("\"decision\":\"deny\"") != std::string::npos);
    h.msg(R"({"t":"perm_request","id":"p2","summary":"rm -rf build"})");
    h.msg(R"({"t":"perm_cancel","id":"p2","reason":"answered_in_terminal"})");
    TEST_ASSERT_EQUAL(0, (int)h.app.perms.size());
    // tasks: completing a known task gives XP
    h.msg(R"({"t":"tasks","sid":"s1","items":[{"id":"1","title":"A","status":"in_progress"}]})");
    uint32_t xp = h.app.pet.xp;
    h.msg(R"({"t":"tasks","sid":"s1","items":[{"id":"1","title":"A","status":"completed"}]})");
    TEST_ASSERT_EQUAL(xp + 2, h.app.pet.xp);
    // session end -> reward, session dropped
    h.msg(R"({"t":"session","sid":"s1","state":"ended"})");
    TEST_ASSERT_NULL(h.app.active_session());
    TEST_ASSERT_EQUAL(1, (int)h.app.stats.sessions_total);
    h.msg(R"({"t":"event","kind":"done","project":"clawd-os","text":"Готово"})");
    TEST_ASSERT_EQUAL(1, (int)h.app.events.size());
    TEST_ASSERT_EQUAL(LinkResult::Ok, h.msg(R"({"t":"ping"})"));
    TEST_ASSERT_EQUAL_STRING(R"({"t":"pong"})", h.last_reply.c_str());
    h.app.on_link_state(false, false);
    TEST_ASSERT_FALSE(h.app.sys.bridge);
}

static void test_time_from_bridge() {
    App app;
    int64_t got = 0;
    app.set_clock = [&](int64_t u) { got = u; };
    app.set_time(0, false);
    std::string r;
    const char *m = R"({"t":"time","utc":1796126400})";
    app.on_link(m, strlen(m), true, r);
    TEST_ASSERT_EQUAL_INT64(1796126400, got);
    TEST_ASSERT_TRUE(app.sys.time_valid);
    const char *bad = R"({"t":"time","utc":5})";
    got = 0;
    app.on_link(bad, strlen(bad), true, r);  // already valid / nonsense → ignored
    TEST_ASSERT_EQUAL_INT64(0, got);
}

static void test_clock_jump_after_boot() {
    App app;
    app.set_time(15, false);  // seconds since boot, before NTP
    app.tick();
    app.focus_start();        // pomodoro started before time sync
    app.set_time(T0, true);   // NTP arrives
    app.tick();
    TEST_ASSERT_EQUAL(FocusPhase::Focus, app.pomo.phase);
    TEST_ASSERT_INT_WITHIN(2, 25 * 60, app.pomo.left(app.now));
}

static void test_reminder() {
    Harness h;
    CalEvent e;
    e.uid = "x";
    e.title = "Дзвінок";
    e.start = T0 + 240;
    e.end = T0 + 1800;
    h.app.cal.events.push_back(e);
    TEST_ASSERT_NOT_NULL(h.app.reminder());
    h.app.reminder_snooze();
    TEST_ASSERT_NULL(h.app.reminder());
    h.app.set_time(T0 + 301, true);
    TEST_ASSERT_NOT_NULL(h.app.reminder());
    h.app.reminder_ok();
    TEST_ASSERT_NULL(h.app.reminder());
}

static void test_persist_roundtrip() {
    Harness h;
    h.app.pet.xp = 345;
    h.app.pet.cookies = 17;
    h.app.todo_add("Купити ялинку", "18:00");
    h.app.settings.city = "Львів";
    h.app.settings.carousel = {ScreenId::Home, ScreenId::Rates};
    std::string js = h.app.save_json();
    App b;
    TEST_ASSERT_TRUE(b.load_json(js.c_str(), js.size()));
    TEST_ASSERT_EQUAL(345, b.pet.xp);
    TEST_ASSERT_EQUAL(17, b.pet.cookies);
    TEST_ASSERT_EQUAL(1, (int)b.todos.size());
    TEST_ASSERT_EQUAL_STRING("Купити ялинку", b.todos[0].title.c_str());
    TEST_ASSERT_EQUAL_STRING("Львів", b.settings.city.c_str());
    TEST_ASSERT_EQUAL(2, (int)b.settings.carousel.size());
    TEST_ASSERT_EQUAL((int)ScreenId::Rates, (int)b.settings.carousel[1]);
    // a state saved before D-76 uses the old numbering: 12 Music, 13 PC monitor, 14 Settings, 19 Rates, 20 Remote
    const char *v1 = R"({"v":1,"settings":{"carousel":[0,12,13,14,19,20]}})";
    App c;
    TEST_ASSERT_TRUE(c.load_json(v1, strlen(v1)));
    TEST_ASSERT_EQUAL(3, (int)c.settings.carousel.size());
    TEST_ASSERT_EQUAL((int)ScreenId::Home, (int)c.settings.carousel[0]);
    TEST_ASSERT_EQUAL((int)ScreenId::Settings, (int)c.settings.carousel[1]);
    TEST_ASSERT_EQUAL((int)ScreenId::Rates, (int)c.settings.carousel[2]);
    // saved between D-76 and D-77 ("screens":2): 10 Oracle, 11 Photo (dropped), 12 Settings, 17 Rates
    const char *v2 = R"({"v":1,"settings":{"screens":2,"carousel":[10,11,12,17]}})";
    App e;
    TEST_ASSERT_TRUE(e.load_json(v2, strlen(v2)));
    TEST_ASSERT_EQUAL(3, (int)e.settings.carousel.size());
    TEST_ASSERT_EQUAL((int)ScreenId::Oracle, (int)e.settings.carousel[0]);
    TEST_ASSERT_EQUAL((int)ScreenId::Settings, (int)e.settings.carousel[1]);
    TEST_ASSERT_EQUAL((int)ScreenId::Rates, (int)e.settings.carousel[2]);
    TEST_ASSERT_FALSE(b.load_json("{bad", 4));
}

static void test_new_year_salute() {
    Harness h;
    int64_t ny = from_local(2027, 1, 1, 0, 0, h.app.settings.tz);
    h.app.set_time(ny + 5, true);
    h.app.tick();
    TEST_ASSERT_TRUE(h.app.salute_until > h.app.now);
    TEST_ASSERT_EQUAL(2027, h.app.salute_year);
    h.app.set_time(ny + 70, true);
    h.app.tick();
    TEST_ASSERT_EQUAL_INT64(0, h.app.salute_until);
}

// ------------------------------------------------------------ wave 2 (D-64…D-74)
// Every possible game against "Хитрий" Clawd: the person never wins.
static int ttt_losses = 0;
static void ttt_all(uint8_t b[9]) {
    int r = ttt_result(b);
    if (r) {
        if (r == 1) ttt_losses++;
        return;
    }
    for (int i = 0; i < 9; i++) {
        if (b[i]) continue;
        b[i] = 1;  // person (X) tries every move
        if (!ttt_result(b)) {
            int m = ttt_move(b, true, 12345);
            b[m] = 2;
            ttt_all(b);
            b[m] = 0;
        } else {
            ttt_all(b);
        }
        b[i] = 0;
    }
}

static void test_tictactoe() {
    uint8_t b[9] = {0};
    ttt_all(b);
    TEST_ASSERT_EQUAL(0, ttt_losses);
    uint8_t win[9] = {2, 2, 0, 1, 1, 0, 0, 0, 0};
    TEST_ASSERT_EQUAL(2, ttt_move(win, true, 1));   // takes the win
    TEST_ASSERT_EQUAL(2, ttt_move(win, false, 1));  // even when easy
    uint8_t block[9] = {1, 1, 0, 0, 2, 0, 0, 0, 0};
    TEST_ASSERT_EQUAL(2, ttt_move(block, true, 1));  // blocks
    uint8_t full[9] = {1, 2, 1, 1, 2, 2, 2, 1, 1};
    TEST_ASSERT_EQUAL(3, ttt_result(full));
    TEST_ASSERT_EQUAL(-1, ttt_move(full, true, 1));
}

static void test_drinks() {
    Drinks d;
    int day = 20000;
    for (int i = 0; i < 7; i++) TEST_ASSERT_FALSE(drink_add(d, Drink::Water, +1, day));
    TEST_ASSERT_TRUE(drink_add(d, Drink::Water, +1, day));   // 8th glass: goal
    TEST_ASSERT_FALSE(drink_add(d, Drink::Water, +1, day));  // once a day
    drink_add(d, Drink::Water, -1, day);
    TEST_ASSERT_EQUAL(8, d.count[0]);
    drink_add(d, Drink::Tea, -1, day);
    TEST_ASSERT_EQUAL(0, d.count[1]);  // never below zero
    TEST_ASSERT_EQUAL_STRING("Ціль на сьогодні є!", drinks_comment(d));
    for (int i = 0; i < 4; i++) drink_add(d, Drink::Coffee, +1, day);
    TEST_ASSERT_EQUAL_STRING("Може, водички?", drinks_comment(d));  // coffee over the limit
    drinks_roll(d, day + 1);
    TEST_ASSERT_EQUAL(0, d.count[0]);
    TEST_ASSERT_EQUAL_STRING("Ще 8 склянок!", drinks_comment(d));
    TEST_ASSERT_TRUE(drink_is_limit(Drink::Cola));
    TEST_ASSERT_FALSE(drink_is_limit(Drink::Tea));
}

static void test_rates_parsers() {
    const char *nbu = R"([{"exchangedate":"28.11.2026","cc":"USD","rate":41.10},{"exchangedate":"29.11.2026","cc":"USD","rate":41.10},
        {"exchangedate":"30.11.2026","cc":"USD","rate":41.2},{"exchangedate":"01.12.2026","cc":"USD","rate":41.3245}])";
    Rate nu;
    TEST_ASSERT_TRUE(parse_nbu_week(nbu, strlen(nbu), nu));
    TEST_ASSERT_FLOAT_WITHIN(0.001, 41.3245, nu.value);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 41.10, nu.week[0]);  // fewer than 7 days: padded with the oldest
    TEST_ASSERT_FLOAT_WITHIN(0.001, 41.2, nu.week[5]);
    TEST_ASSERT_TRUE(nu.valid);
    Rate bad;
    TEST_ASSERT_FALSE(parse_nbu_week("[]", 2, bad));
    TEST_ASSERT_FALSE(bad.valid);
    const char *cg = R"({"prices":[[1,90000],[2,91000],[3,92000],[4,93000],[5,94000],[6,95000],[7,96000],[8,97100]]})";
    Rate btc;
    btc.code = "BTC";
    TEST_ASSERT_TRUE(parse_coingecko_week(cg, strlen(cg), btc));
    TEST_ASSERT_FLOAT_WITHIN(1, 97100, btc.value);
    TEST_ASSERT_FLOAT_WITHIN(1, 91000, btc.week[0]);
    TEST_ASSERT_TRUE(btc.change_pct() > 6 && btc.change_pct() < 7);
    TEST_ASSERT_EQUAL_STRING("$97,1k", rate_text(btc).c_str());
    Rate usd;
    usd.valid = true;
    usd.value = 41.32f;
    TEST_ASSERT_EQUAL_STRING("41,32", rate_text(usd).c_str());
    usd.value = 1005.4f;
    TEST_ASSERT_EQUAL_STRING("1005", rate_text(usd).c_str());  // hryvnias never get "$" or "k"
}

static void test_modes_and_texts() {
    TEST_ASSERT_EQUAL(ClaudeMode::Normal, next_mode(ClaudeMode::Plan));
    TEST_ASSERT_EQUAL(ClaudeMode::Auto, next_mode(ClaudeMode::Normal));
    TEST_ASSERT_EQUAL(ClaudeMode::Plan, next_mode(ClaudeMode::Auto));
    TEST_ASSERT_EQUAL(ClaudeMode::Auto, mode_from_wire("acceptEdits"));
    TEST_ASSERT_EQUAL_STRING("План", mode_name(ClaudeMode::Plan));
    TEST_ASSERT_EQUAL(3, tokens_in_coffee(1240000));
    TEST_ASSERT_TRUE(magic_answer_count() >= 80);
    TEST_ASSERT_TRUE(fortune_count() >= 120);
    for (int i = 0; i < 50; i++) {
        std::string v = gen_name(false, (uint32_t)i * 2654435761u);
        std::string c = gen_name(true, (uint32_t)i * 2654435761u);
        TEST_ASSERT_TRUE(v.size() >= 4 && v.size() < 40);
        TEST_ASSERT_TRUE(c.find(": ") != std::string::npos);
        for (char ch : v) TEST_ASSERT_TRUE(isalnum((unsigned char)ch) || ch == '_');
    }
}

static void test_diary() {
    DayStats d;
    d.sessions = 2;
    d.lines_added = 120;
    d.water = 5;
    d.bugs = 9;
    std::string e = diary_entry(d, 20000);
    TEST_ASSERT_TRUE(e.find("120 рядків") != std::string::npos);
    TEST_ASSERT_TRUE(e.find("9 багів") != std::string::npos);
    TEST_ASSERT_TRUE(e.find("5 склянок") != std::string::npos);
    TEST_ASSERT_EQUAL_STRING(e.c_str(), diary_entry(d, 20000).c_str());  // same day, same text
    DayStats quiet;
    TEST_ASSERT_TRUE(diary_entry(quiet, 1).size() > 10);
    Pet p;
    Stats s;
    s.tokens_total = 880000;
    std::string h = next_badge_hint(p, s);
    TEST_ASSERT_TRUE(h.find("Мільйон") != std::string::npos);
    TEST_ASSERT_TRUE(h.find("120 тис.") != std::string::npos);
}

static void test_wave2_protocol() {
    Harness h;
    h.msg(R"({"t":"mode","sid":"s1","mode":"plan"})");
    TEST_ASSERT_EQUAL(ClaudeMode::Plan, h.app.session_stats.mode);
    h.msg(R"({"t":"session_stats","sid":"s1","project":"clawd-os","tokens_in":1020000,"tokens_out":220000,"per_hour":180000,"day":[{"from":1,"to":100,"kind":"work"},{"from":100,"to":160,"kind":"wait"}]})");
    TEST_ASSERT_EQUAL(1020000, (int)h.app.session_stats.tokens_in);
    TEST_ASSERT_EQUAL(2, (int)h.app.session_stats.day.size());
    TEST_ASSERT_EQUAL(1, h.app.session_stats.day[1].kind);
    h.msg(R"({"t":"git","repo":"clawd-os","branch":"feat/apps","dirty":4,"ahead":2,"commits":[{"sha":"b17e5871234","msg":"m","author":"Claude","at":5,"add":18,"del":3,"files":2}]})");
    TEST_ASSERT_TRUE(h.app.project.valid);
    TEST_ASSERT_EQUAL_STRING("b17e587", h.app.project.commits[0].sha.c_str());
    TEST_ASSERT_EQUAL(2, (int)h.app.project.ahead);
    size_t ev = h.app.events.size();
    h.msg(R"({"t":"ci","state":"failing","passed":2,"total":3,"pr":{"number":42,"title":"Apps","state":"open"}})");
    TEST_ASSERT_EQUAL(CiState::Failing, h.app.project.ci);
    TEST_ASSERT_EQUAL(42, h.app.project.pr_number);
    TEST_ASSERT_EQUAL(ev + 1, h.app.events.size());  // a failing CI becomes an event
    // PC-dependent messages are gone (D-76): ignored
    TEST_ASSERT_EQUAL((int)LinkResult::Ignored, (int)h.msg(R"({"t":"pc","cpu":10})"));
    TEST_ASSERT_EQUAL((int)LinkResult::Ignored, (int)h.msg(R"({"t":"media","state":"playing"})"));
    // actions → messages to the bridge
    h.app.set_mode(ClaudeMode::Auto);
    TEST_ASSERT_TRUE(h.sent.back().find("\"set_mode\"") != std::string::npos && h.sent.back().find("\"auto\"") != std::string::npos);
    h.app.subscribe(kTopicProject);
    TEST_ASSERT_TRUE(h.sent.back().find("project") != std::string::npos);
}

static void test_wave2_rewards_and_persist() {
    Harness h;
    uint32_t xp = h.app.pet.xp, ck = h.app.pet.cookies;
    for (int i = 0; i < 8; i++) h.app.drink(Drink::Water, +1);
    TEST_ASSERT_EQUAL(xp + 5, h.app.pet.xp);
    TEST_ASSERT_EQUAL(ck + 1, h.app.pet.cookies);
    TEST_ASSERT_EQUAL(8, h.app.stats.today.water);
    for (int i = 0; i < 10; i++) h.app.ttt_finished(1, false);
    TEST_ASSERT_TRUE((h.app.pet.badges >> 17) & 1u);  // "Хрестики"
    TEST_ASSERT_EQUAL(h.app.local_day(), h.app.pet.badge_day[17]);
    h.app.pet.fortune_day = 123;
    std::string js = h.app.save_json();
    App b;
    TEST_ASSERT_TRUE(b.load_json(js.c_str(), js.size()));
    TEST_ASSERT_EQUAL(8, b.drinks.count[0]);
    TEST_ASSERT_EQUAL(123, b.pet.fortune_day);
    TEST_ASSERT_EQUAL(h.app.pet.badge_day[17], b.pet.badge_day[17]);
    TEST_ASSERT_EQUAL(10, b.stats.ttt_wins);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_civil_roundtrip);
    RUN_TEST(test_kyiv_dst);
    RUN_TEST(test_plural_and_duration);
    RUN_TEST(test_levels);
    RUN_TEST(test_economy_rewards);
    RUN_TEST(test_economy_needs_and_shop);
    RUN_TEST(test_outfit_priority);
    RUN_TEST(test_pomodoro);
    RUN_TEST(test_limits);
    RUN_TEST(test_seasons_and_holidays);
    RUN_TEST(test_weather_text);
    RUN_TEST(test_ics);
    RUN_TEST(test_open_meteo);
    RUN_TEST(test_pairing_and_auth);
    RUN_TEST(test_protocol_flow);
    RUN_TEST(test_time_from_bridge);
    RUN_TEST(test_clock_jump_after_boot);
    RUN_TEST(test_reminder);
    RUN_TEST(test_persist_roundtrip);
    RUN_TEST(test_new_year_salute);
    RUN_TEST(test_tictactoe);
    RUN_TEST(test_drinks);
    RUN_TEST(test_rates_parsers);
    RUN_TEST(test_modes_and_texts);
    RUN_TEST(test_diary);
    RUN_TEST(test_wave2_protocol);
    RUN_TEST(test_wave2_rewards_and_persist);
    return UNITY_END();
}
