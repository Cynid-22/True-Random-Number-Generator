#include "test_framework.h"
#include "test_data.h"
#include "../src/core/app_state.h"
#include "../src/logic/formats/card_formats.h"
#include "../src/logic/formats/dice_formats.h"
#include "../src/logic/formats/number_formats.h"
#include "../src/logic/output_export.h"
#include "../src/logic/output_generator.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

using CSPRNG::DiceRange;
using CSPRNG::DiceRoll;
using CSPRNG::DiceTerm;
using CSPRNG::GenerationResult;
using CSPRNG::UniformDraws;
using Entropy::EntropySource;
using Tests::MICROPHONE_ONLY;
using Tests::TextOf;

namespace {

constexpr size_t TOTAL_BYTES = 8;
constexpr int STANDARD_DECK_CARDS = 52;

struct Draw {
    uint64_t value;
    uint64_t range;
};

Draw Face(int64_t face, int64_t sides) {
    return {static_cast<uint64_t>(face - 1), static_cast<uint64_t>(sides)};
}

std::vector<uint8_t> BytesFor(std::initializer_list<Draw> draws) {
    std::vector<uint8_t> bytes;
    for (const Draw& draw : draws) {
        const uint64_t raw = (UINT64_MAX / draw.range - 1) * draw.range + draw.value;
        for (int shift = 56; shift >= 0; shift -= 8)
            bytes.push_back(static_cast<uint8_t>(raw >> shift));
    }
    return bytes;
}

std::vector<uint8_t> RepeatedDraw(Draw draw, size_t count) {
    std::vector<uint8_t> bytes;
    const std::vector<uint8_t> one = BytesFor({draw});
    for (size_t i = 0; i < count; i++)
        bytes.insert(bytes.end(), one.begin(), one.end());
    return bytes;
}

int64_t TotalOf(const std::vector<uint8_t>& binaryValue) {
    uint64_t bits = 0;
    for (size_t i = 0; i < TOTAL_BYTES && i < binaryValue.size(); i++)
        bits |= static_cast<uint64_t>(binaryValue[i]) << (8 * i);
    return static_cast<int64_t>(bits);
}

std::string RollText(const char* notation, const std::vector<uint8_t>& bytes,
                     bool showRolls = true) {
    UniformDraws draws(bytes);
    std::vector<uint8_t> binaryValue;
    const std::string text = TextOf(
        CSPRNG::RollDice(draws, CSPRNG::ParseDiceNotation(notation), showRolls, binaryValue));
    CHECK_EQ(binaryValue.size(), TOTAL_BYTES);
    CHECK_EQ(std::to_string(TotalOf(binaryValue)), text.substr(0, text.find(' ')));
    return text;
}

bool Parses(const char* notation) {
    const DiceRoll roll = CSPRNG::ParseDiceNotation(notation);
    return roll.error.empty() && !roll.terms.empty();
}

bool IsRejected(const char* notation) {
    const DiceRoll roll = CSPRNG::ParseDiceNotation(notation);
    return !roll.error.empty() && roll.terms.empty();
}

DiceTerm FirstTerm(const char* notation) {
    const DiceRoll roll = CSPRNG::ParseDiceNotation(notation);
    return roll.terms.empty() ? DiceTerm{} : roll.terms.front();
}

DiceRange RangeOf(const char* notation) {
    return CSPRNG::DiceRangeOf(CSPRNG::ParseDiceNotation(notation));
}

bool RangeIs(const char* notation, int64_t lowest, int64_t highest) {
    const DiceRange range = RangeOf(notation);
    return !range.noLowest && !range.noHighest && range.lowest == lowest &&
           range.highest == highest;
}

std::string CoinText(std::initializer_list<Draw> draws, int style, bool showTally,
                     std::vector<uint8_t>& binaryValue) {
    const std::vector<uint8_t> bytes = BytesFor(draws);
    UniformDraws coinDraws(bytes);
    return TextOf(CSPRNG::FlipCoins(coinDraws, static_cast<int>(draws.size()), style, showTally,
                                    binaryValue));
}

CSPRNG::CardDeal Deal(int deck, int deckCount, int hands, int cardsPerHand,
                      bool suitSymbols = false, bool sortHands = false) {
    CSPRNG::CardDeal deal;
    deal.deck = deck;
    deal.deckCount = deckCount;
    deal.hands = hands;
    deal.cardsPerHand = cardsPerHand;
    deal.suitSymbols = suitSymbols;
    deal.sortHands = sortHands;
    return deal;
}

std::vector<uint8_t> FirstCardDraws(const CSPRNG::CardDeal& deal) {
    std::vector<uint8_t> bytes;
    const int shoe = CSPRNG::CardsInShoe(deal);
    for (long long i = 0; i < CSPRNG::CardsDealt(deal); i++) {
        const std::vector<uint8_t> draw = BytesFor({{0, static_cast<uint64_t>(shoe - i)}});
        bytes.insert(bytes.end(), draw.begin(), draw.end());
    }
    return bytes;
}

std::string DealText(const CSPRNG::CardDeal& deal, const std::vector<uint8_t>& bytes,
                     std::vector<uint8_t>& binaryValue) {
    UniformDraws draws(bytes);
    return TextOf(CSPRNG::DealCards(draws, deal, binaryValue));
}

std::vector<uint8_t> DealtCards(const CSPRNG::CardDeal& deal, uint64_t seed) {
    const std::vector<uint8_t> bytes = Tests::RandomBytes(
        seed, static_cast<size_t>(CSPRNG::CardsDealt(deal)) * CSPRNG::UNIFORM_DRAW_BYTES + 64);
    std::vector<uint8_t> binaryValue;
    DealText(deal, bytes, binaryValue);
    return binaryValue;
}

void FeedFullMicrophoneStartup() {
    g_state.entropyPool.SecureWipe();
    g_state.entropyPool.AddDataPoints(
        Tests::SamplePoints(EntropySource::Microphone, Tests::FIRST_FULL_CREDIT_SEED, 0,
                            Entropy::STARTUP_SAMPLE_COUNT),
        MICROPHONE_ONLY);
}

std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (true) {
        const size_t end = text.find('\n', start);
        lines.push_back(text.substr(start, end == std::string::npos ? std::string::npos
                                                                    : end - start));
        if (end == std::string::npos)
            return lines;
        start = end + 1;
    }
}

std::string OutputText(const GenerationResult& result) {
    return std::string(result.output.begin(),
                       std::find(result.output.begin(), result.output.end(), '\0'));
}

void SetNotation(OutputSettings& settings, const char* notation) {
    std::fill(settings.diceNotation.begin(), settings.diceNotation.end(), '\0');
    std::copy(notation, notation + strlen(notation), settings.diceNotation.begin());
}

}

TEST(DiceUseTheSameRejectionAsIntegerRange) {
    const uint64_t SIX_SIDES = 6;
    const uint64_t firstAccepted = (0 - SIX_SIDES) % SIX_SIDES;
    std::vector<uint8_t> bytes;
    for (uint64_t raw : {firstAccepted - 1, firstAccepted}) {
        for (int shift = 56; shift >= 0; shift -= 8)
            bytes.push_back(static_cast<uint8_t>(raw >> shift));
    }

    size_t byteIndex = 0;
    uint64_t value = SIX_SIDES;
    CHECK(CSPRNG::TryDrawBelow(bytes, byteIndex, SIX_SIDES, value));
    CHECK_EQ(value, firstAccepted % SIX_SIDES);
    CHECK_EQ(byteIndex, 2 * CSPRNG::UNIFORM_DRAW_BYTES);

    bool allDrawsRejected = true;
    std::vector<uint8_t> binaryValue;
    const std::string integer =
        TextOf(CSPRNG::GenerateInteger(bytes, 1, 6, allDrawsRejected, binaryValue));
    CHECK(!allDrawsRejected);
    const std::string face = std::to_string(1 + firstAccepted % SIX_SIDES);
    CHECK_EQ(integer, face);
    CHECK_EQ(RollText("d6", bytes), face + " = [" + face + "]");
}

TEST(DiceNotationAcceptsEveryConstruct) {
    const char* const accepted[] = {
        "3d6",        "d20",       "3d6+2",        "d20-1",     "-d4+10",   "2d8 + d6",
        "D6",         "d%",        "4dF",          "4df",       "2d20kh1",  "2d20k1",
        "2d20kl1",    "4d6dl1",    "4d6d1",        "4d6dh1",    "4d6kh",    "4d6dl",
        "3d6!",       "3d6!>=5",   "3d6!5",        "3d6!>4",    "d6r1",     "d6r<3",
        "d6r<=2",     "d6r>5",     "d6r>=5",       "d6r=3",     "2d6ro<3",  "2d6ro",
        "10d10>=8",   "10d10>7",   "10d10<=2",     "10d10<3",   "10d10=10", "10d10!10>=8",
        "4dfr=-1",    "4dF>=0",    "1000d1000000", "d2",        "4d6r1dl1", "2d20kh1+5-d4",
    };
    for (const char* notation : accepted) {
        if (!Parses(notation))
            Tests::RecordFailure(__FILE__, __LINE__, std::string("accepts ") + notation);
    }

    const DiceRoll sum = CSPRNG::ParseDiceNotation("3d6+2");
    CHECK_EQ(sum.terms.size(), size_t(2));
    if (sum.terms.size() == 2) {
        CHECK_EQ(sum.terms[0].count, int64_t(3));
        CHECK_EQ(sum.terms[0].sides, int64_t(6));
        CHECK(sum.terms[1].isConstant);
        CHECK_EQ(sum.terms[1].constant, int64_t(2));
    }
    CHECK_EQ(FirstTerm("-d4+10").sign, -1);
    CHECK_EQ(FirstTerm("d%").sides, int64_t(100));
    CHECK(FirstTerm("4dF").fudge);

    const DiceTerm dropLowest = FirstTerm("4d6dl1");
    CHECK_EQ(dropLowest.keep, int(CSPRNG::DICE_DROP_LOWEST));
    CHECK_EQ(dropLowest.keepCount, int64_t(1));
    CHECK_EQ(FirstTerm("4d6d2").keep, int(CSPRNG::DICE_DROP_LOWEST));
    CHECK_EQ(FirstTerm("4d6d2").keepCount, int64_t(2));
    CHECK_EQ(FirstTerm("2d20k1").keep, int(CSPRNG::DICE_KEEP_HIGHEST));
    CHECK_EQ(FirstTerm("2d20kl1").keep, int(CSPRNG::DICE_KEEP_LOWEST));
    CHECK_EQ(FirstTerm("4d6dh1").keep, int(CSPRNG::DICE_DROP_HIGHEST));

    const DiceTerm exploding = FirstTerm("3d6!");
    CHECK(exploding.explode.set);
    CHECK_EQ(exploding.explode.comparison, int(CSPRNG::DICE_EQUAL));
    CHECK_EQ(exploding.explode.value, int64_t(6));

    const DiceTerm rerollForever = FirstTerm("d6r1");
    CHECK(rerollForever.reroll.set && !rerollForever.rerollOnce);
    CHECK_EQ(rerollForever.reroll.value, int64_t(1));
    const DiceTerm rerollOnce = FirstTerm("2d6ro<3");
    CHECK(rerollOnce.rerollOnce);
    CHECK_EQ(rerollOnce.reroll.comparison, int(CSPRNG::DICE_LESS));
    CHECK_EQ(rerollOnce.reroll.value, int64_t(3));

    const DiceTerm successes = FirstTerm("10d10!10>=8");
    CHECK_EQ(successes.explode.value, int64_t(10));
    CHECK(successes.success.set);
    CHECK_EQ(successes.success.comparison, int(CSPRNG::DICE_GREATER_OR_EQUAL));
    CHECK_EQ(successes.success.value, int64_t(8));
    CHECK_EQ(FirstTerm("4dfr=-1").reroll.value, int64_t(-1));

    const DiceTerm rerollThenTarget = FirstTerm("10d10r1>=8");
    CHECK_EQ(rerollThenTarget.reroll.value, int64_t(1));
    CHECK_EQ(rerollThenTarget.success.comparison, int(CSPRNG::DICE_GREATER_OR_EQUAL));
    CHECK_EQ(rerollThenTarget.success.value, int64_t(8));
    const DiceTerm rerollCondition = FirstTerm("10d10r>=8");
    CHECK_EQ(rerollCondition.reroll.comparison, int(CSPRNG::DICE_GREATER_OR_EQUAL));
    CHECK(!rerollCondition.success.set);
    const DiceTerm keepThenTarget = FirstTerm("4d6kh>=5");
    CHECK_EQ(keepThenTarget.keepCount, int64_t(1));
    CHECK(keepThenTarget.success.set);
}

TEST(DiceNotationRejectsWhatItCannotRoll) {
    const char* const rejected[] = {
        "",           "   ",          "d",           "3d",         "3x6",       "d1",
        "0d6",        "1001d6",       "d1000001",    "3d6+",       "3d6++2",    "5",
        "4d6dl4",     "1d6dl1",       "4d6kh5",      "4d6kh0",     "d6r<7",     "d6r>=1",
        "d6!>=1",     "d6r<6!6",      "4dF!",        "3d6!!",      "d6r1r2",    "4d6kh1dl1",
        "10d10>=8>=9", "d6>=",        "3d6*2",       "d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6+d6",
        "d1000000000000", "1000d6+1000d6+1000d6+1000d6+1000d6+1000d6+1000d6+1000d6+1000d6+1000d6+1d6",
        "2d6ro>=1",   "d6 x",         "d6\xC3\xA9",
    };
    for (const char* notation : rejected) {
        if (!IsRejected(notation))
            Tests::RecordFailure(__FILE__, __LINE__, std::string("rejects ") + notation);
    }
    CHECK_EQ(FirstTerm("d6r").reroll.value, int64_t(1));
    CHECK_EQ(FirstTerm("d6 6").sides, int64_t(66));
}

TEST(DiceRollsShowEachDie) {
    CHECK_EQ(RollText("3d6+2", BytesFor({Face(4, 6), Face(1, 6), Face(6, 6)})),
             std::string("13 = [4, 1, 6] + 2"));
    CHECK_EQ(RollText("3d6+2", BytesFor({Face(4, 6), Face(1, 6), Face(6, 6)}), false),
             std::string("13"));
    CHECK_EQ(RollText("4d6dl1", BytesFor({Face(6, 6), Face(4, 6), Face(3, 6), Face(1, 6)})),
             std::string("13 = [6, 4, 3, (1)]"));
    CHECK_EQ(RollText("4d6dh1", BytesFor({Face(6, 6), Face(4, 6), Face(3, 6), Face(1, 6)})),
             std::string("8 = [(6), 4, 3, 1]"));
    CHECK_EQ(RollText("2d20kh1", BytesFor({Face(7, 20), Face(15, 20)})),
             std::string("15 = [(7), 15]"));
    CHECK_EQ(RollText("2d20kl1", BytesFor({Face(7, 20), Face(15, 20)})),
             std::string("7 = [7, (15)]"));
    CHECK_EQ(RollText("3d6kh2", BytesFor({Face(5, 6), Face(5, 6), Face(5, 6)})),
             std::string("10 = [(5), 5, 5]"));
    CHECK_EQ(RollText("d20-1", BytesFor({Face(1, 20)})), std::string("0 = [1] - 1"));
    CHECK_EQ(RollText("-d4", BytesFor({Face(3, 4)})), std::string("-3 = -[3]"));
    CHECK_EQ(RollText("d%", BytesFor({Face(100, 100)})), std::string("100 = [100]"));
    CHECK_EQ(RollText("3d6!", BytesFor({Face(6, 6), Face(2, 6), Face(5, 6), Face(1, 6)})),
             std::string("14 = [6!, 2, 5, 1]"));
    CHECK_EQ(RollText("2d6ro<3", BytesFor({Face(1, 6), Face(5, 6), Face(4, 6)})),
             std::string("9 = [(1), 5, 4]"));
    CHECK_EQ(RollText("4dF", BytesFor({{0, 3}, {1, 3}, {2, 3}, {2, 3}})),
             std::string("1 = [-, 0, +, +]"));
    CHECK_EQ(RollText("5d10>=8", BytesFor({Face(9, 10), Face(2, 10), Face(8, 10), Face(10, 10),
                                           Face(5, 10)})),
             std::string("3 = [9*, 2, 8*, 10*, 5]"));
    CHECK_EQ(RollText("2d6+d4-1", BytesFor({Face(3, 6), Face(2, 6), Face(4, 4)})),
             std::string("8 = [3, 2] + [4] - 1"));
}

TEST(DiceRerollForeverDrawsFromTheFacesThatStand) {
    CHECK_EQ(RollText("d6r1", BytesFor({{0, 5}})), std::string("2 = [2]"));
    CHECK_EQ(RollText("d6r1", BytesFor({{4, 5}})), std::string("6 = [6]"));
    CHECK_EQ(RollText("d6r<3", BytesFor({{0, 4}})), std::string("3 = [3]"));
    CHECK_EQ(RollText("d6r>4", BytesFor({{3, 4}})), std::string("4 = [4]"));
    CHECK_EQ(RollText("d6r=3", BytesFor({{1, 5}})), std::string("2 = [2]"));
    CHECK_EQ(RollText("d6r=3", BytesFor({{2, 5}})), std::string("4 = [4]"));
    CHECK_EQ(RollText("4dfr=0", BytesFor({{0, 2}, {1, 2}, {1, 2}, {1, 2}})),
             std::string("2 = [-, +, +, +]"));
}

TEST(DiceTopUpRandomBytesMidRoll) {
    const DiceRoll roll = CSPRNG::ParseDiceNotation("3d6!");
    const std::vector<uint8_t> firstBytes = BytesFor({Face(6, 6)});
    size_t topUps = 0;
    UniformDraws draws(firstBytes, [&topUps](size_t byteCount) {
        topUps++;
        CHECK_EQ(byteCount % CSPRNG::UNIFORM_DRAW_BYTES, size_t(0));
        return BytesFor({Face(6, 6), Face(2, 6), Face(3, 6), Face(4, 6)});
    });
    std::vector<uint8_t> binaryValue;
    const std::string text = TextOf(CSPRNG::RollDice(draws, roll, true, binaryValue));
    CHECK_EQ(text, std::string("21 = [6!, 6!, 2, 3, 4]"));
    CHECK_EQ(topUps, size_t(1));

    const std::vector<uint8_t> tooFew = BytesFor({Face(1, 6)});
    UniformDraws withoutTopUp(tooFew);
    CHECK_THROWS(CSPRNG::RollDice(withoutTopUp, roll, true, binaryValue));
}

TEST(DiceExplosionCapFailsInsteadOfCutting) {
    const DiceRoll roll = CSPRNG::ParseDiceNotation("d6!>1");
    CHECK(roll.error.empty());
    const std::vector<uint8_t> bytes = RepeatedDraw(Face(6, 6), 1);
    UniformDraws draws(bytes, [](size_t byteCount) {
        return RepeatedDraw(Face(6, 6), byteCount / CSPRNG::UNIFORM_DRAW_BYTES);
    });
    std::vector<uint8_t> binaryValue;
    CHECK_THROWS(CSPRNG::RollDice(draws, roll, false, binaryValue));
    CHECK(binaryValue.empty());
}

TEST(DiceRangesCoverEveryConstruct) {
    CHECK(RangeIs("3d6+2", 5, 20));
    CHECK(RangeIs("4d6dl1", 3, 18));
    CHECK(RangeIs("2d20kh1", 1, 20));
    CHECK(RangeIs("d6r1", 2, 6));
    CHECK(RangeIs("d6r<3", 3, 6));
    CHECK(RangeIs("d6r>4", 1, 4));
    CHECK(RangeIs("2d6ro<3", 2, 12));
    CHECK(RangeIs("4dF", -4, 4));
    CHECK(RangeIs("4d6!kh3", 3, 18));
    CHECK(RangeIs("d20-d4", -3, 19));
    CHECK(RangeIs("10d10>=8", 0, 10));
    CHECK(RangeIs("5d6>=1", 5, 5));
    CHECK(RangeIs("5d6>6", 0, 0));
    CHECK(RangeIs("d%", 1, 100));

    const DiceRange exploding = RangeOf("3d6!");
    CHECK(exploding.noHighest && !exploding.noLowest);
    CHECK_EQ(exploding.lowest, int64_t(3));
    const DiceRange negativeExploding = RangeOf("-d6!");
    CHECK(negativeExploding.noLowest && !negativeExploding.noHighest);
    CHECK_EQ(negativeExploding.highest, int64_t(-1));
    const DiceRange both = RangeOf("d6!-d6!");
    CHECK(both.noLowest && both.noHighest);
    const DiceRange explodingSuccesses = RangeOf("5d10!10>=8");
    CHECK(explodingSuccesses.noHighest);
}

TEST(DiceBitsAndDrawBudgets) {
    const auto bitsOf = [](const char* notation) {
        return CSPRNG::DiceBits(CSPRNG::ParseDiceNotation(notation));
    };
    const auto budgetOf = [](const char* notation) {
        return CSPRNG::DiceDrawBudget(CSPRNG::ParseDiceNotation(notation));
    };
    CHECK(std::fabs(bitsOf("3d6+2") - 3.0 * std::log2(6.0)) < 1e-9);
    CHECK(std::fabs(bitsOf("d6r1") - std::log2(5.0)) < 1e-9);
    CHECK(std::fabs(bitsOf("2d6ro<3") - 2.0 * std::log2(6.0)) < 1e-9);
    CHECK(std::fabs(bitsOf("4dF") - 4.0 * std::log2(3.0)) < 1e-9);
    CHECK_EQ(bitsOf("x"), 0.0);
    CHECK_EQ(budgetOf("3d6"), size_t(3));
    CHECK_EQ(budgetOf("2d6ro"), size_t(4));
    CHECK_EQ(budgetOf("3d6!"), size_t(4));
    CHECK_EQ(budgetOf("2d6ro!"), size_t(5));
    CHECK_EQ(budgetOf("d6!>1"), size_t(6));
    CHECK_EQ(budgetOf("d6!>3"), size_t(2));
    CHECK_EQ(budgetOf("d1000000!>1"), size_t(16));
    CHECK_EQ(budgetOf("3d6+d4+7"), size_t(4));
    CHECK_EQ(budgetOf("3x6"), size_t(0));
}

TEST(CoinFlipsReadAsWordsLettersOrDigits) {
    std::vector<uint8_t> binaryValue;
    CHECK_EQ(CoinText({{1, 2}, {0, 2}, {1, 2}}, COIN_STYLE_WORDS, false, binaryValue),
             std::string("Heads Tails Heads"));
    CHECK(binaryValue == std::vector<uint8_t>({1, 0, 1}));
    CHECK_EQ(CoinText({{1, 2}, {0, 2}, {1, 2}}, COIN_STYLE_LETTERS, true, binaryValue),
             std::string("H T H (2 heads, 1 tail)"));
    CHECK_EQ(CoinText({{0, 2}, {0, 2}}, COIN_STYLE_DIGITS, true, binaryValue),
             std::string("0 0 (0 heads, 2 tails)"));
    CHECK_EQ(CoinText({{1, 2}}, COIN_STYLE_COUNT, false, binaryValue), std::string("Heads"));

    std::vector<uint8_t> empty;
    UniformDraws draws(empty);
    CHECK_THROWS(CSPRNG::FlipCoins(draws, 0, COIN_STYLE_WORDS, false, binaryValue));
}

TEST(CardDecksHoldTheRightCards) {
    CHECK_EQ(CSPRNG::CardsInDeck(CARD_DECK_STANDARD), 52);
    CHECK_EQ(CSPRNG::CardsInDeck(CARD_DECK_WITH_JOKERS), 54);
    CHECK_EQ(CSPRNG::CardsInDeck(CARD_DECK_PIQUET), 32);
    CHECK_EQ(CSPRNG::CardsInDeck(CARD_DECK_EUCHRE), 24);
    CHECK_EQ(CSPRNG::CardName(0, true), std::string("2\xE2\x99\xA3"));
    CHECK_EQ(CSPRNG::CardName(8, false), std::string("10C"));
    CHECK_EQ(CSPRNG::CardName(25, true), std::string("A\xE2\x99\xA6"));
    CHECK_EQ(CSPRNG::CardName(38, false), std::string("AH"));
    CHECK_EQ(CSPRNG::CardName(51, true), std::string("A\xE2\x99\xA0"));
    CHECK_EQ(CSPRNG::CardName(CSPRNG::FIRST_JOKER_CARD, true), std::string("Joker"));

    const struct {
        int deck;
        int deckCount;
        int lowestRank;
        size_t jokers;
    } decks[] = {
        {CARD_DECK_STANDARD, 1, 0, 0}, {CARD_DECK_WITH_JOKERS, 1, 0, 2},
        {CARD_DECK_PIQUET, 1, 5, 0},   {CARD_DECK_EUCHRE, 1, 7, 0},
        {CARD_DECK_STANDARD, 2, 0, 0}, {CARD_DECK_WITH_JOKERS, 3, 0, 6},
    };
    for (const auto& deck : decks) {
        const CSPRNG::CardDeal deal =
            Deal(deck.deck, deck.deckCount, 1, CSPRNG::CardsInDeck(deck.deck) * deck.deckCount);
        const std::vector<uint8_t> cards = DealtCards(deal, 11);
        CHECK_EQ(cards.size(), static_cast<size_t>(CSPRNG::CardsInShoe(deal)));
        std::map<uint8_t, int> copies;
        for (uint8_t card : cards)
            copies[card]++;
        size_t jokers = 0;
        for (const auto& [card, count] : copies) {
            if (card >= CSPRNG::FIRST_JOKER_CARD) {
                jokers += static_cast<size_t>(count);
                continue;
            }
            CHECK(card % CSPRNG::CARDS_PER_SUIT >= deck.lowestRank);
            CHECK_EQ(count, deck.deckCount);
        }
        CHECK_EQ(jokers, deck.jokers);
        CHECK_EQ(copies.size() * static_cast<size_t>(deck.deckCount),
                 cards.size() - jokers + (deck.jokers > 0 ? 2 * deck.deckCount : 0));
    }
}

TEST(CardsAreDealtAsText) {
    std::vector<uint8_t> binaryValue;
    const CSPRNG::CardDeal fiveCards = Deal(CARD_DECK_STANDARD, 1, 1, 5, true);
    CHECK_EQ(DealText(fiveCards, FirstCardDraws(fiveCards), binaryValue),
             std::string("2\xE2\x99\xA3 3\xE2\x99\xA3 4\xE2\x99\xA3 5\xE2\x99\xA3 6\xE2\x99\xA3"));
    CHECK(binaryValue == std::vector<uint8_t>({0, 1, 2, 3, 4}));

    const CSPRNG::CardDeal twoHands = Deal(CARD_DECK_STANDARD, 1, 2, 2);
    CHECK_EQ(DealText(twoHands, FirstCardDraws(twoHands), binaryValue),
             std::string("Hand 1: 2C 3C\nHand 2: 4C 5C"));

    const std::vector<uint8_t> aceFirst = BytesFor({{51, 52}, {0, 51}, {0, 50}});
    CHECK_EQ(DealText(Deal(CARD_DECK_STANDARD, 1, 1, 3), aceFirst, binaryValue),
             std::string("AS 3C 4C"));
    CHECK_EQ(DealText(Deal(CARD_DECK_STANDARD, 1, 1, 3, false, true), aceFirst, binaryValue),
             std::string("AS 4C 3C"));
    CHECK(binaryValue == std::vector<uint8_t>({51, 2, 1}));

    const std::vector<uint8_t> jokerFirst = BytesFor({{53, 54}, {0, 53}});
    CHECK_EQ(DealText(Deal(CARD_DECK_WITH_JOKERS, 1, 1, 2, false, true), jokerFirst, binaryValue),
             std::string("3C Joker"));

    CHECK_THROWS(DealText(Deal(CARD_DECK_STANDARD, 1, 5, 11), FirstCardDraws(fiveCards),
                          binaryValue));
    CHECK_THROWS(DealText(Deal(CARD_DECK_STANDARD, 1, 0, 5), FirstCardDraws(fiveCards),
                          binaryValue));
}

TEST(CardDealLimitsAndBits) {
    OutputSettings settings;
    settings.outputFormat = FORMAT_DEAL_CARDS;
    settings.cardHands = 5;
    settings.cardsPerHand = 11;
    CHECK(!CSPRNG::CardDealError(settings).empty());
    settings.cardDeckCount = 2;
    CHECK(CSPRNG::CardDealError(settings).empty());
    settings.cardDeckCount = AppConfig::CARD_MAX_DECKS + 5;
    CHECK_EQ(CSPRNG::CardDealOf(settings).deckCount, AppConfig::CARD_MAX_DECKS);
    settings.cardHands = 0;
    CHECK(!CSPRNG::CardDealError(settings).empty());
    settings.outputFormat = FORMAT_DICE;
    CHECK(CSPRNG::CardDealError(settings).empty());

    double fullDeckBits = 0.0;
    for (int cards = 2; cards <= STANDARD_DECK_CARDS; cards++)
        fullDeckBits += std::log2(static_cast<double>(cards));
    CHECK(std::fabs(CSPRNG::CardDealBits(Deal(CARD_DECK_STANDARD, 1, 1, 52)) - fullDeckBits) <
          1e-6);
    const double fiveCardBits = std::log2(52.0 * 51.0 * 50.0 * 49.0 * 48.0);
    CHECK(std::fabs(CSPRNG::CardDealBits(Deal(CARD_DECK_STANDARD, 1, 1, 5)) - fiveCardBits) <
          1e-6);
    CHECK_EQ(CSPRNG::CardDealBits(Deal(CARD_DECK_STANDARD, 1, 6, 10)), 0.0);
}

TEST(DiceCoinsAndCardsGenerateEndToEnd) {
    FeedFullMicrophoneStartup();
    OutputSettings dice;
    dice.outputFormat = FORMAT_DICE;
    SetNotation(dice, "3d6+2");
    dice.outputQuantity = 4;
    dice.numberListItems = true;
    const GenerationResult rolls = CSPRNG::GenerateOutput(MICROPHONE_ONLY, dice);
    CHECK(rolls.success);
    const std::vector<std::string> rollLines = Lines(OutputText(rolls));
    CHECK_EQ(rollLines.size(), size_t(4));
    CHECK_EQ(rolls.binaryOutput.size(), 4 * TOTAL_BYTES);
    for (size_t i = 0; i < rollLines.size() && rolls.binaryOutput.size() == 4 * TOTAL_BYTES;
         i++) {
        const std::vector<uint8_t> totalBytes(rolls.binaryOutput.begin() + i * TOTAL_BYTES,
                                              rolls.binaryOutput.begin() + (i + 1) * TOTAL_BYTES);
        const int64_t total = TotalOf(totalBytes);
        CHECK(total >= 5 && total <= 20);
        const std::string prefix = std::to_string(i + 1) + ". " + std::to_string(total) + " = [";
        CHECK_EQ(rollLines[i].substr(0, prefix.size()), prefix);
        CHECK_EQ(rollLines[i].substr(rollLines[i].size() - 5), std::string("] + 2"));
    }

    SetNotation(dice, "3d6+");
    const GenerationResult badNotation = CSPRNG::GenerateOutput(MICROPHONE_ONLY, dice);
    CHECK(!badNotation.success);
    CHECK_EQ(badNotation.errorMessage, std::string("The dice notation ends too early."));
    CHECK(badNotation.output.empty());

    OutputSettings coins;
    coins.outputFormat = FORMAT_COIN_FLIP;
    coins.coinFlipsPerItem = 4;
    coins.coinStyle = COIN_STYLE_LETTERS;
    coins.outputQuantity = 3;
    const GenerationResult flips = CSPRNG::GenerateOutput(MICROPHONE_ONLY, coins);
    CHECK(flips.success);
    const std::vector<std::string> flipLines = Lines(OutputText(flips));
    CHECK_EQ(flipLines.size(), size_t(3));
    for (const std::string& line : flipLines) {
        CHECK_EQ(line.size(), size_t(7));
        for (size_t i = 0; i < line.size(); i++)
            CHECK(i % 2 == 1 ? line[i] == ' ' : (line[i] == 'H' || line[i] == 'T'));
    }
    CHECK_EQ(flips.binaryOutput.size(), size_t(12));

    OutputSettings cards;
    cards.outputFormat = FORMAT_DEAL_CARDS;
    cards.cardHands = 2;
    cards.cardsPerHand = 5;
    cards.cardSuitSymbols = false;
    cards.outputQuantity = 2;
    cards.numberListItems = true;
    const GenerationResult deals = CSPRNG::GenerateOutput(MICROPHONE_ONLY, cards);
    CHECK(deals.success);
    const std::string dealText = OutputText(deals);
    CHECK_EQ(Lines(dealText).size(), size_t(4));
    CHECK_EQ(dealText.substr(0, 8), std::string("Hand 1: "));
    CHECK(dealText.find("1. ") == std::string::npos);
    CHECK_EQ(deals.joinedItemLengths.size(), size_t(2));
    CHECK_EQ(deals.joinedSeparatorLength, size_t(1));
    CHECK_EQ(deals.binaryOutput.size(), size_t(20));
    for (size_t deal = 0; deal * 10 < deals.binaryOutput.size(); deal++) {
        std::vector<uint8_t> dealt(deals.binaryOutput.begin() + deal * 10,
                                   deals.binaryOutput.begin() + (deal + 1) * 10);
        std::sort(dealt.begin(), dealt.end());
        CHECK(std::adjacent_find(dealt.begin(), dealt.end()) == dealt.end());
    }

    cards.cardsPerHand = 30;
    const GenerationResult tooMany = CSPRNG::GenerateOutput(MICROPHONE_ONLY, cards);
    CHECK(!tooMany.success);
    CHECK(!tooMany.errorMessage.empty());
}

TEST(DiceCoinAndCardSettingsAreExported) {
    const auto exportedSettings = []() {
        std::string exported;
        for (const OutputSetting& setting : CaptureOutputSettings())
            exported += setting.name + "=" + setting.value + ";";
        return exported;
    };
    const OutputSettings defaults;
    g_state.outputQuantity = 1;

    g_state.outputFormat = FORMAT_DICE;
    SetNotation(g_state, "4d6dl1");
    CHECK_EQ(exportedSettings(), std::string("quantity=1;notation=4d6dl1;showDice=true;"));

    g_state.outputFormat = FORMAT_COIN_FLIP;
    g_state.coinFlipsPerItem = 10;
    g_state.coinStyle = COIN_STYLE_LETTERS;
    CHECK_EQ(exportedSettings(), std::string("quantity=1;flips=10;style=H / T;tally=false;"));

    g_state.outputFormat = FORMAT_DEAL_CARDS;
    g_state.cardDeck = CARD_DECK_PIQUET;
    g_state.cardHands = 4;
    g_state.cardsPerHand = 8;
    CHECK_EQ(exportedSettings(),
             std::string("quantity=1;deck=Piquet 32 (7 to A);decks=1;hands=4;cardsPerHand=8;"
                         "suitSymbols=true;sortedHands=false;"));

    g_state.outputFormat = FORMAT_DECIMAL;
    g_state.diceNotation = defaults.diceNotation;
    g_state.coinFlipsPerItem = defaults.coinFlipsPerItem;
    g_state.coinStyle = defaults.coinStyle;
    g_state.cardDeck = defaults.cardDeck;
    g_state.cardHands = defaults.cardHands;
    g_state.cardsPerHand = defaults.cardsPerHand;
}
