#include "dice_formats.h"
#include "../../crypto/secure_mem.h"
#include "cancellation.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace CSPRNG {

static constexpr size_t DICE_CANCEL_CHECK_MASK = 0x3FF;
static constexpr int64_t FUDGE_LOWEST_FACE = -1;
static constexpr int64_t FUDGE_HIGHEST_FACE = 1;
static constexpr int64_t FUDGE_FACE_COUNT = 3;
static constexpr int64_t PERCENTILE_SIDES = 100;
static constexpr double DICE_MAX_CHAIN_LENGTH = 16.0;
static constexpr size_t TOTAL_BYTES = sizeof(int64_t);

struct FaceInterval {
  int64_t low;
  int64_t high;
};

static constexpr FaceInterval NO_FACES = {1, 0};

static int64_t LowestFace(const DiceTerm &term) {
  return term.fudge ? FUDGE_LOWEST_FACE : 1;
}

static int64_t HighestFace(const DiceTerm &term) {
  return term.fudge ? FUDGE_HIGHEST_FACE : term.sides;
}

static int64_t FaceCount(const DiceTerm &term) {
  return HighestFace(term) - LowestFace(term) + 1;
}

static FaceInterval Intersect(FaceInterval a, FaceInterval b) {
  return {std::max(a.low, b.low), std::min(a.high, b.high)};
}

static int64_t SizeOf(FaceInterval faces) {
  return faces.low > faces.high ? 0 : faces.high - faces.low + 1;
}

static bool Matches(const DiceCondition &condition, int64_t face) {
  switch (condition.comparison) {
  case DICE_LESS:
    return face < condition.value;
  case DICE_LESS_OR_EQUAL:
    return face <= condition.value;
  case DICE_GREATER:
    return face > condition.value;
  case DICE_GREATER_OR_EQUAL:
    return face >= condition.value;
  default:
    return face == condition.value;
  }
}

static FaceInterval MatchingFaces(const DiceCondition &condition, const DiceTerm &term) {
  if (!condition.set)
    return NO_FACES;
  const int64_t low = LowestFace(term);
  const int64_t high = HighestFace(term);
  FaceInterval faces = NO_FACES;
  switch (condition.comparison) {
  case DICE_LESS:
    faces = {low, condition.value - 1};
    break;
  case DICE_LESS_OR_EQUAL:
    faces = {low, condition.value};
    break;
  case DICE_GREATER:
    faces = {condition.value + 1, high};
    break;
  case DICE_GREATER_OR_EQUAL:
    faces = {condition.value, high};
    break;
  default:
    faces = {condition.value, condition.value};
    break;
  }
  return Intersect(faces, {low, high});
}

static FaceInterval RerolledAwayFaces(const DiceTerm &term) {
  return term.rerollOnce ? NO_FACES : MatchingFaces(term.reroll, term);
}

static int64_t AllowedFaceCount(const DiceTerm &term) {
  return FaceCount(term) - SizeOf(RerolledAwayFaces(term));
}

static int64_t AllowedFacesMatching(const DiceCondition &condition, const DiceTerm &term) {
  const FaceInterval matching = MatchingFaces(condition, term);
  return SizeOf(matching) - SizeOf(Intersect(matching, RerolledAwayFaces(term)));
}

static int64_t KeptDiceWithoutExplosions(const DiceTerm &term) {
  switch (term.keep) {
  case DICE_KEEP_HIGHEST:
  case DICE_KEEP_LOWEST:
    return term.keepCount;
  case DICE_DROP_HIGHEST:
  case DICE_DROP_LOWEST:
    return term.count - term.keepCount;
  default:
    return term.count;
  }
}

class DiceParser {
public:
  explicit DiceParser(std::string_view notation) {
    for (char character : notation) {
      if (!std::isspace(static_cast<unsigned char>(character)))
        m_text.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
    }
  }

  DiceRoll Parse() {
    DiceRoll roll;
    if (m_text.empty()) {
      roll.error = "Enter dice notation, such as 3d6+2.";
      return roll;
    }

    int sign = Accept('-') ? -1 : 1;
    if (sign > 0)
      Accept('+');
    int64_t totalDice = 0;
    bool hasDice = false;
    while (m_error.empty()) {
      if (roll.terms.size() >= static_cast<size_t>(AppConfig::DICE_MAX_TERMS)) {
        Fail("Use at most " + std::to_string(AppConfig::DICE_MAX_TERMS) +
             " terms joined by + and -.");
        break;
      }
      DiceTerm term;
      if (!ReadTerm(sign, term))
        break;
      if (!term.isConstant) {
        hasDice = true;
        totalDice += term.count;
        if (totalDice > AppConfig::DICE_MAX_TOTAL_DICE) {
          Fail("Roll at most " + std::to_string(AppConfig::DICE_MAX_TOTAL_DICE) +
               " dice in all.");
          break;
        }
      }
      roll.terms.push_back(term);
      if (AtEnd())
        break;
      if (Accept('+'))
        sign = 1;
      else if (Accept('-'))
        sign = -1;
      else
        FailUnexpected();
    }

    if (m_error.empty() && !hasDice)
      Fail("Add at least one die, such as d6.");
    if (!m_error.empty()) {
      roll.terms.clear();
      roll.error = m_error;
    }
    return roll;
  }

private:
  bool AtEnd() const { return m_at >= m_text.size(); }

  char Peek() const { return AtEnd() ? '\0' : m_text[m_at]; }

  bool Accept(char character) {
    if (AtEnd() || m_text[m_at] != character)
      return false;
    m_at++;
    return true;
  }

  bool HasFailed() const { return !m_error.empty(); }

  bool Fail(const std::string &message) {
    if (m_error.empty())
      m_error = message;
    return false;
  }

  bool FailUnexpected() {
    if (AtEnd())
      return Fail("The dice notation ends too early.");
    const char character = m_text[m_at];
    if (character > ' ' && character < 0x7F)
      return Fail(std::string("Unexpected \"") + character + "\" in the dice notation.");
    return Fail("Unexpected character in the dice notation.");
  }

  bool ReadNumber(int64_t &value) {
    if (!std::isdigit(static_cast<unsigned char>(Peek())))
      return false;
    int64_t number = 0;
    while (std::isdigit(static_cast<unsigned char>(Peek()))) {
      number = number * 10 + (m_text[m_at++] - '0');
      if (number > AppConfig::DICE_MAX_NUMBER)
        return Fail("Numbers in dice notation go up to " +
                    std::to_string(AppConfig::DICE_MAX_NUMBER) + ".");
    }
    value = number;
    return true;
  }

  bool ReadComparison(int &comparison) {
    if (Accept('<')) {
      comparison = Accept('=') ? DICE_LESS_OR_EQUAL : DICE_LESS;
      return true;
    }
    if (Accept('>')) {
      comparison = Accept('=') ? DICE_GREATER_OR_EQUAL : DICE_GREATER;
      return true;
    }
    if (Accept('=')) {
      comparison = DICE_EQUAL;
      return true;
    }
    return false;
  }

  bool ReadCondition(DiceCondition &condition) {
    int comparison = DICE_EQUAL;
    const bool hasComparison = ReadComparison(comparison);
    const bool negative = hasComparison && Accept('-');
    int64_t value = 0;
    if (!ReadNumber(value)) {
      if (HasFailed())
        return false;
      if (hasComparison)
        return Fail("Put a number after <, >, <=, >= or =.");
      return true;
    }
    condition.set = true;
    condition.comparison = comparison;
    condition.value = negative ? -value : value;
    return true;
  }

  bool ReadSides(DiceTerm &term) {
    if (Accept('%')) {
      term.sides = PERCENTILE_SIDES;
      return true;
    }
    if (Accept('f')) {
      term.fudge = true;
      term.sides = FUDGE_FACE_COUNT;
      return true;
    }
    int64_t sides = 0;
    if (!ReadNumber(sides)) {
      if (HasFailed())
        return false;
      return Fail("Put the number of sides after d, as in d6, d% or dF.");
    }
    if (sides < 2)
      return Fail("Dice need at least 2 sides.");
    if (sides > AppConfig::DICE_MAX_SIDES)
      return Fail("Dice can have at most " + std::to_string(AppConfig::DICE_MAX_SIDES) +
                  " sides.");
    term.sides = sides;
    return true;
  }

  bool ReadTerm(int sign, DiceTerm &term) {
    term = DiceTerm{};
    term.sign = sign;
    int64_t count = 0;
    const bool hasCount = ReadNumber(count);
    if (HasFailed())
      return false;
    if (!Accept('d')) {
      if (!hasCount)
        return FailUnexpected();
      term.isConstant = true;
      term.constant = count;
      return true;
    }
    if (hasCount && count < 1)
      return Fail("Roll at least 1 die in each group.");
    if (count > AppConfig::DICE_MAX_COUNT)
      return Fail("Roll at most " + std::to_string(AppConfig::DICE_MAX_COUNT) +
                  " dice in one group.");
    term.count = hasCount ? count : 1;
    return ReadSides(term) && ReadModifiers(term) && CheckTerm(term);
  }

  bool ReadExplode(DiceTerm &term) {
    if (term.explode.set)
      return Fail("Use ! once per dice group.");
    DiceCondition condition;
    if (!ReadCondition(condition))
      return false;
    if (!condition.set)
      condition = {true, DICE_EQUAL, HighestFace(term)};
    term.explode = condition;
    return true;
  }

  bool ReadReroll(DiceTerm &term) {
    if (term.reroll.set)
      return Fail("Use r or ro once per dice group.");
    term.rerollOnce = Accept('o');
    DiceCondition condition;
    if (!ReadCondition(condition))
      return false;
    if (!condition.set)
      condition = {true, DICE_EQUAL, LowestFace(term)};
    term.reroll = condition;
    return true;
  }

  bool ReadKeepOrDrop(DiceTerm &term, bool keep) {
    if (term.keep != DICE_KEEP_ALL)
      return Fail("Use one keep or drop (k, kh, kl, d, dh, dl) per dice group.");
    if (Accept('h'))
      term.keep = keep ? DICE_KEEP_HIGHEST : DICE_DROP_HIGHEST;
    else if (Accept('l'))
      term.keep = keep ? DICE_KEEP_LOWEST : DICE_DROP_LOWEST;
    else
      term.keep = keep ? DICE_KEEP_HIGHEST : DICE_DROP_LOWEST;
    int64_t keepCount = 1;
    if (!ReadNumber(keepCount) && HasFailed())
      return false;
    term.keepCount = keepCount;
    return true;
  }

  bool ReadSuccessTarget(DiceTerm &term) {
    if (term.success.set)
      return Fail("Use one success target (such as >=8) per dice group.");
    return ReadCondition(term.success);
  }

  bool ReadModifiers(DiceTerm &term) {
    while (!AtEnd()) {
      const char character = Peek();
      bool read = true;
      if (Accept('!'))
        read = ReadExplode(term);
      else if (Accept('r'))
        read = ReadReroll(term);
      else if (Accept('k'))
        read = ReadKeepOrDrop(term, true);
      else if (Accept('d'))
        read = ReadKeepOrDrop(term, false);
      else if (character == '<' || character == '>' || character == '=')
        read = ReadSuccessTarget(term);
      else
        return true;
      if (!read)
        return false;
    }
    return true;
  }

  bool CheckTerm(const DiceTerm &term) {
    if (term.reroll.set && SizeOf(MatchingFaces(term.reroll, term)) >= FaceCount(term))
      return Fail("The reroll condition matches every face, so no roll would stand.");
    if (term.explode.set) {
      if (term.fudge)
        return Fail("Fudge dice (dF) can't explode.");
      if (AllowedFacesMatching(term.explode, term) >= AllowedFaceCount(term))
        return Fail("The explode condition matches every face, so the dice would never stop.");
    }
    const std::string count = std::to_string(term.count);
    switch (term.keep) {
    case DICE_KEEP_HIGHEST:
    case DICE_KEEP_LOWEST:
      if (term.keepCount < 1 || term.keepCount > term.count)
        return Fail("Keep between 1 and " + count + " of the " + count + " dice.");
      break;
    case DICE_DROP_HIGHEST:
    case DICE_DROP_LOWEST:
      if (term.count < 2)
        return Fail("Roll at least 2 dice to drop one.");
      if (term.keepCount < 1 || term.keepCount >= term.count)
        return Fail("Drop between 1 and " + std::to_string(term.count - 1) + " of the " +
                    count + " dice.");
      break;
    }
    return true;
  }

  std::string m_text;
  size_t m_at = 0;
  std::string m_error;
};

DiceRoll ParseDiceNotation(std::string_view notation) {
  return DiceParser(notation).Parse();
}

std::string_view DiceNotationOf(const OutputSettings &settings) {
  if (settings.diceNotation.empty())
    return {};
  const char *notation = settings.diceNotation.data();
  return std::string_view(notation, strnlen(notation, settings.diceNotation.size()));
}

std::string DiceNotationError(const OutputSettings &settings) {
  if (settings.outputFormat != FORMAT_DICE)
    return "";
  return ParseDiceNotation(DiceNotationOf(settings)).error;
}

static void AddRange(DiceRange &range, int sign, int64_t lowest, int64_t highest,
                     bool noHighest) {
  if (sign > 0) {
    range.lowest += lowest;
    range.highest += highest;
    range.noHighest = range.noHighest || noHighest;
  } else {
    range.lowest -= highest;
    range.highest -= lowest;
    range.noLowest = range.noLowest || noHighest;
  }
}

DiceRange DiceRangeOf(const DiceRoll &roll) {
  DiceRange range;
  for (const DiceTerm &term : roll.terms) {
    if (term.isConstant) {
      AddRange(range, term.sign, term.constant, term.constant, false);
      continue;
    }
    const FaceInterval rerolledAway = RerolledAwayFaces(term);
    int64_t lowestFace = LowestFace(term);
    int64_t highestFace = HighestFace(term);
    if (SizeOf(rerolledAway) > 0) {
      if (rerolledAway.low <= lowestFace)
        lowestFace = rerolledAway.high + 1;
      if (rerolledAway.high >= highestFace)
        highestFace = rerolledAway.low - 1;
    }
    const int64_t kept = KeptDiceWithoutExplosions(term);
    const bool canExplode = term.explode.set && AllowedFacesMatching(term.explode, term) > 0;
    const bool keptGrowsWithExplosions =
        canExplode && term.keep != DICE_KEEP_HIGHEST && term.keep != DICE_KEEP_LOWEST;
    if (term.success.set) {
      const int64_t successFaces = AllowedFacesMatching(term.success, term);
      const bool canSucceed = successFaces > 0;
      const bool canFail = successFaces < AllowedFaceCount(term);
      AddRange(range, term.sign, canFail ? 0 : kept, canSucceed ? kept : 0,
               keptGrowsWithExplosions && canSucceed);
    } else {
      AddRange(range, term.sign, kept * lowestFace, kept * highestFace,
               keptGrowsWithExplosions);
    }
  }
  return range;
}

double DiceBits(const DiceRoll &roll) {
  double bits = 0.0;
  for (const DiceTerm &term : roll.terms) {
    if (!term.isConstant)
      bits += static_cast<double>(term.count) *
              std::log2(static_cast<double>(AllowedFaceCount(term)));
  }
  return bits;
}

size_t DiceDrawBudget(const DiceRoll &roll) {
  if (!roll.error.empty() || roll.terms.empty())
    return 0;
  double draws = 0.0;
  for (const DiceTerm &term : roll.terms) {
    if (term.isConstant)
      continue;
    double termDraws = static_cast<double>(term.count);
    if (term.reroll.set && term.rerollOnce)
      termDraws *= 2.0;
    if (term.explode.set) {
      const int64_t allowed = AllowedFaceCount(term);
      const double chainLength =
          static_cast<double>(allowed) /
          static_cast<double>(allowed - AllowedFacesMatching(term.explode, term));
      termDraws *= std::min(chainLength, DICE_MAX_CHAIN_LENGTH);
    }
    draws += termDraws;
  }
  return static_cast<size_t>(std::ceil(draws));
}

struct RolledDie {
  int64_t value = 0;
  bool rerolled = false;
  bool dropped = false;
  bool exploded = false;
  bool success = false;
};

static void AppendText(std::vector<char> &output, std::string_view text) {
  Crypto::ReserveWithoutLeavingCopies(output, text.size());
  output.insert(output.end(), text.begin(), text.end());
}

static void AppendDie(std::vector<RolledDie> &dice, const RolledDie &die) {
  Crypto::ReserveWithoutLeavingCopies(dice, 1);
  dice.push_back(die);
}

static int64_t DrawFace(UniformDraws &draws, const DiceTerm &term, FaceInterval rerolledAway) {
  const int64_t skipped = SizeOf(rerolledAway);
  const uint64_t faceChoices = static_cast<uint64_t>(FaceCount(term) - skipped);
  int64_t face = LowestFace(term) + static_cast<int64_t>(draws.Below(faceChoices));
  if (skipped > 0 && face >= rerolledAway.low)
    face += skipped;
  return face;
}

static void RollTermDice(UniformDraws &draws, const DiceTerm &term,
                         std::vector<RolledDie> &dice, size_t &rolledCount) {
  const FaceInterval rerolledAway = RerolledAwayFaces(term);
  int64_t diceLeft = term.count;
  while (diceLeft > 0) {
    diceLeft--;
    if ((rolledCount & DICE_CANCEL_CHECK_MASK) == 0)
      ThrowIfGenerationCancelled();
    if (++rolledCount > AppConfig::DICE_MAX_ROLLED_PER_ITEM)
      throw TooManyDice();
    RolledDie die;
    die.value = DrawFace(draws, term, rerolledAway);
    if (term.rerollOnce && Matches(term.reroll, die.value)) {
      RolledDie firstRoll = die;
      firstRoll.rerolled = true;
      AppendDie(dice, firstRoll);
      die.value = DrawFace(draws, term, NO_FACES);
    }
    if (term.explode.set && Matches(term.explode, die.value)) {
      die.exploded = true;
      diceLeft++;
    }
    AppendDie(dice, die);
  }
}

static void ApplyKeepOrDrop(const DiceTerm &term, std::vector<RolledDie> &dice) {
  if (term.keep == DICE_KEEP_ALL)
    return;
  std::vector<size_t> order;
  for (size_t i = 0; i < dice.size(); i++) {
    if (!dice[i].rerolled)
      order.push_back(i);
  }
  const bool lowestFirst = term.keep == DICE_KEEP_HIGHEST || term.keep == DICE_DROP_LOWEST;
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    return lowestFirst ? dice[a].value < dice[b].value : dice[a].value > dice[b].value;
  });
  const size_t keepCount = static_cast<size_t>(term.keepCount);
  const bool keeps = term.keep == DICE_KEEP_HIGHEST || term.keep == DICE_KEEP_LOWEST;
  const size_t dropCount = keeps ? order.size() - std::min(keepCount, order.size())
                                 : std::min(keepCount, order.size());
  for (size_t i = 0; i < dropCount; i++)
    dice[order[i]].dropped = true;
  Crypto::SecureClearVector(order);
}

static int64_t CountedValue(const DiceTerm &term, std::vector<RolledDie> &dice) {
  int64_t value = 0;
  for (RolledDie &die : dice) {
    if (die.rerolled || die.dropped)
      continue;
    if (term.success.set) {
      die.success = Matches(term.success, die.value);
      if (die.success)
        value++;
    } else {
      value += die.value;
    }
  }
  return value;
}

static void AppendDieText(std::vector<char> &output, const DiceTerm &term,
                          const RolledDie &die) {
  const bool notCounted = die.rerolled || die.dropped;
  if (notCounted)
    AppendText(output, "(");
  if (term.fudge)
    AppendText(output, die.value > 0 ? "+" : (die.value < 0 ? "-" : "0"));
  else
    AppendText(output, std::to_string(die.value));
  if (die.exploded)
    AppendText(output, "!");
  if (die.success)
    AppendText(output, "*");
  if (notCounted)
    AppendText(output, ")");
}

std::vector<char> RollDice(UniformDraws &draws, const DiceRoll &roll, bool showRolls,
                           std::vector<uint8_t> &binaryValue) {
  if (!roll.error.empty())
    throw std::runtime_error("Dice: " + roll.error);
  if (roll.terms.empty())
    throw std::runtime_error("Dice: there are no dice to roll.");

  binaryValue.clear();
  std::vector<char> breakdown;
  std::vector<RolledDie> dice;
  std::vector<char> output;
  try {
    int64_t total = 0;
    size_t rolledCount = 0;
    for (size_t t = 0; t < roll.terms.size(); t++) {
      const DiceTerm &term = roll.terms[t];
      if (t > 0)
        AppendText(breakdown, term.sign < 0 ? " - " : " + ");
      else if (term.sign < 0)
        AppendText(breakdown, "-");
      if (term.isConstant) {
        total += term.sign * term.constant;
        AppendText(breakdown, std::to_string(term.constant));
        continue;
      }
      Crypto::SecureClearVector(dice);
      RollTermDice(draws, term, dice, rolledCount);
      ApplyKeepOrDrop(term, dice);
      total += term.sign * CountedValue(term, dice);
      AppendText(breakdown, "[");
      for (size_t i = 0; i < dice.size(); i++) {
        if (i > 0)
          AppendText(breakdown, ", ");
        AppendDieText(breakdown, term, dice[i]);
      }
      AppendText(breakdown, "]");
    }

    AppendText(output, std::to_string(total));
    if (showRolls) {
      AppendText(output, " = ");
      AppendText(output, std::string_view(breakdown.data(), breakdown.size()));
    }
    const uint64_t totalBits = static_cast<uint64_t>(total);
    binaryValue.resize(TOTAL_BYTES);
    for (size_t i = 0; i < TOTAL_BYTES; i++)
      binaryValue[i] = static_cast<uint8_t>(totalBits >> (8 * i));
  } catch (...) {
    Crypto::SecureClearVector(breakdown);
    Crypto::SecureClearVector(dice);
    Crypto::SecureClearVector(output);
    Crypto::SecureClearVector(binaryValue);
    throw;
  }
  Crypto::SecureClearVector(breakdown);
  Crypto::SecureClearVector(dice);
  return output;
}

static const char *const COIN_HEADS[COIN_STYLE_COUNT] = {"Heads", "H", "1"};
static const char *const COIN_TAILS[COIN_STYLE_COUNT] = {"Tails", "T", "0"};
static const char *const COIN_STYLE_NAMES[COIN_STYLE_COUNT] = {"Heads / Tails", "H / T",
                                                              "1 / 0"};

int CoinFlipCount(const OutputSettings &settings) {
  return std::clamp(settings.coinFlipsPerItem, AppConfig::COIN_MIN_FLIPS,
                    AppConfig::COIN_MAX_FLIPS);
}

const char *CoinStyleName(int style) {
  return COIN_STYLE_NAMES[(style >= 0 && style < COIN_STYLE_COUNT) ? style : COIN_STYLE_WORDS];
}

static std::string CountOf(size_t count, const char *word) {
  return std::to_string(count) + " " + word + (count == 1 ? "" : "s");
}

std::vector<char> FlipCoins(UniformDraws &draws, int flipCount, int style, bool showTally,
                            std::vector<uint8_t> &binaryValue) {
  if (flipCount < 1)
    throw std::runtime_error("Coin Flip: flip at least one coin.");
  if (style < 0 || style >= COIN_STYLE_COUNT)
    style = COIN_STYLE_WORDS;

  binaryValue.clear();
  std::vector<char> output;
  try {
    size_t heads = 0;
    Crypto::ReserveWithoutLeavingCopies(binaryValue, static_cast<size_t>(flipCount));
    for (int i = 0; i < flipCount; i++) {
      if ((static_cast<size_t>(i) & DICE_CANCEL_CHECK_MASK) == 0)
        ThrowIfGenerationCancelled();
      const bool isHeads = draws.Below(2) == 1;
      if (isHeads)
        heads++;
      binaryValue.push_back(isHeads ? 1 : 0);
      if (i > 0)
        AppendText(output, " ");
      AppendText(output, isHeads ? COIN_HEADS[style] : COIN_TAILS[style]);
    }
    if (showTally) {
      const size_t tails = static_cast<size_t>(flipCount) - heads;
      AppendText(output, " (" + CountOf(heads, "head") + ", " + CountOf(tails, "tail") + ")");
    }
  } catch (...) {
    Crypto::SecureClearVector(output);
    Crypto::SecureClearVector(binaryValue);
    throw;
  }
  return output;
}

}
