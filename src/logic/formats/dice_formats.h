#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "../../core/output_settings.h"
#include "uniform_draw.h"

namespace CSPRNG {

enum DiceComparison : int {
  DICE_EQUAL = 0,
  DICE_LESS = 1,
  DICE_LESS_OR_EQUAL = 2,
  DICE_GREATER = 3,
  DICE_GREATER_OR_EQUAL = 4
};

struct DiceCondition {
  bool set = false;
  int comparison = DICE_EQUAL;
  int64_t value = 0;
};

enum DiceKeep : int {
  DICE_KEEP_ALL = 0,
  DICE_KEEP_HIGHEST = 1,
  DICE_KEEP_LOWEST = 2,
  DICE_DROP_HIGHEST = 3,
  DICE_DROP_LOWEST = 4
};

struct DiceTerm {
  int sign = 1;
  bool isConstant = false;
  int64_t constant = 0;
  int64_t count = 1;
  int64_t sides = 6;
  bool fudge = false;
  DiceCondition explode;
  DiceCondition reroll;
  bool rerollOnce = false;
  int keep = DICE_KEEP_ALL;
  int64_t keepCount = 0;
  DiceCondition success;
};

struct DiceRoll {
  std::vector<DiceTerm> terms;
  std::string error;
};

class TooManyDice : public std::runtime_error {
public:
  TooManyDice()
      : std::runtime_error("Dice: more than " +
                           std::to_string(AppConfig::DICE_MAX_ROLLED_PER_ITEM) +
                           " dice in one roll. Use a narrower explode condition.") {}
};

struct DiceRange {
  int64_t lowest = 0;
  int64_t highest = 0;
  bool noLowest = false;
  bool noHighest = false;
};

DiceRoll ParseDiceNotation(std::string_view notation);

std::string_view DiceNotationOf(const OutputSettings &settings);

std::string DiceNotationError(const OutputSettings &settings);

DiceRange DiceRangeOf(const DiceRoll &roll);

double DiceBits(const DiceRoll &roll);

size_t DiceDrawBudget(const DiceRoll &roll);

std::vector<char> RollDice(UniformDraws &draws, const DiceRoll &roll, bool showRolls,
                           std::vector<uint8_t> &binaryValue);

int CoinFlipCount(const OutputSettings &settings);

const char *CoinStyleName(int style);

std::vector<char> FlipCoins(UniformDraws &draws, int flipCount, int style, bool showTally,
                            std::vector<uint8_t> &binaryValue);

}
