// Wave 2 logic (D-64…D-73): tic-tac-toe, drinks, rates parsers, diary text,
// name generator, magic ball / fortune texts, Claude modes. No LVGL / Arduino.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>
#include "model.h"

namespace clawd {

// ---------------------------------------------------------------- Claude mode (D-64)
const char *mode_name(ClaudeMode m);   // "План", "Звичайний", "Авто"
const char *mode_wire(ClaudeMode m);   // "plan", "normal", "auto"
ClaudeMode mode_from_wire(const char *s);
ClaudeMode next_mode(ClaudeMode m);    // Plan → Normal → Auto → Plan
// "~3 кави": tokens translated into cups of coffee (≈ 400 тис. токенів на каву).
int tokens_in_coffee(uint64_t tokens);

// ---------------------------------------------------------------- tic-tac-toe (D-72)
// board: 0 empty, 1 = X (person), 2 = O (Clawd)
// returns 0 game goes on, 1 X won, 2 O won, 3 draw
int ttt_result(const uint8_t b[9]);
// Clawd's move for O. hard: perfect play (minimax); easy: often a random cell.
int ttt_move(const uint8_t b[9], bool hard, uint32_t rnd);

// ---------------------------------------------------------------- drinks (D-66)
const char *drink_name(Drink d);
bool drink_is_limit(Drink d);  // coffee, cola: a limit; water, tea: a goal
// Adds delta (+1 / -1) to today's count; rolls the counters over at midnight.
// Returns true when the water goal was reached just now (reward once a day).
bool drink_add(Drinks &d, Drink k, int delta, int32_t local_day);
void drinks_roll(Drinks &d, int32_t local_day);
const char *drinks_comment(const Drinks &d);  // Clawd's line between the glasses

// ---------------------------------------------------------------- rates (D-68)
// NBU: https://bank.gov.ua/NBU_Exchange/exchange_site?start=YYYYMMDD&end=YYYYMMDD&valcode=usd&sort=exchangedate&order=asc&json
// NBU week (exchange_site?start=…&end=…&sort=exchangedate&order=asc&json): the
// last entry is the current rate; one HTTPS request per currency instead of 7.
bool parse_nbu_week(const char *json, size_t len, Rate &out);
// CoinGecko: /api/v3/coins/bitcoin/market_chart?vs_currency=usd&days=7&interval=daily
bool parse_coingecko_week(const char *json, size_t len, Rate &out);
// "41,32", "$97,1k"
std::string rate_text(const Rate &r);

// ---------------------------------------------------------------- diary (D-67)
// Clawd's handwritten note for a day (deterministic for the same day).
std::string diary_entry(const DayStats &d, int32_t day_seed);
// "Наступна: «Мільйон» — ще 120 тис." or "" when every badge is earned.
std::string next_badge_hint(const Pet &p, const Stats &s);

// ---------------------------------------------------------------- randomizers (D-71)
int magic_answer_count();
const char *magic_answer(int i);
int fortune_count();
const char *fortune_text(int i);
// Joke variable or commit name, offline.
std::string gen_name(bool commit, uint32_t rnd);

}  // namespace clawd
