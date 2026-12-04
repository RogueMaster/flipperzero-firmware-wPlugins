#include "include/domain/game_rules.h"

uint8_t game_rules_suggested_impostors(uint8_t player_count) {
  if (!game_rules_validate_player_count(player_count)) {
    return 1;
  }
  const uint8_t quarter = (uint8_t)((uint32_t)player_count * 25u / 100u);
  // quarter == 1 gives the same result either way
  // mull-ignore-next: cxx_lt_to_le
  return quarter < 1u ? 1u : quarter;
}

bool game_rules_validate_player_count(uint8_t n) {
  return n >= IMPOSTOR_MIN_PLAYERS && n <= IMPOSTOR_MAX_PLAYERS;
}

uint8_t game_rules_max_impostors(uint8_t player_count) {
  if (!game_rules_validate_player_count(player_count)) {
    return 0;
  }
  return (uint8_t)(player_count - 2u);
}

bool game_rules_validate_impostor_count(uint8_t player_count,
                                        uint8_t impostor_count) {
  return impostor_count >= 1 &&
         impostor_count <= game_rules_max_impostors(player_count);
}
