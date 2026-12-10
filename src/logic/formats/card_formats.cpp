#include "card_formats.h"
#include "../../crypto/secure_mem.h"
#include "cancellation.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace CSPRNG {

static constexpr size_t CARD_CANCEL_CHECK_MASK = 0x3FF;
static constexpr int JOKERS_PER_DECK = 2;

struct DeckShape {
  const char *name;
  uint8_t lowestRank;
  bool jokers;
};

static const DeckShape DECK_SHAPES[CARD_DECK_COUNT] = {
    {"Standard 52", 0, false},
    {"52 + 2 jokers", 0, true},
    {"Piquet 32 (7 to A)", 5, false},
    {"Euchre 24 (9 to A)", 7, false},
};

static const char *const RANK_NAMES[CARDS_PER_SUIT] = {"2", "3",  "4", "5", "6", "7", "8",
                                                      "9", "10", "J", "Q", "K", "A"};
static const char *const SUIT_SYMBOLS[SUIT_COUNT] = {"\xE2\x99\xA3", "\xE2\x99\xA6",
                                                     "\xE2\x99\xA5", "\xE2\x99\xA0"};
static const char *const SUIT_LETTERS[SUIT_COUNT] = {"C", "D", "H", "S"};
static const char JOKER_NAME[] = "Joker";

static const DeckShape &ShapeOf(int deck) {
  return DECK_SHAPES[(deck >= 0 && deck < CARD_DECK_COUNT) ? deck : CARD_DECK_STANDARD];
}

const char *CardDeckName(int deck) { return ShapeOf(deck).name; }

int CardsInDeck(int deck) {
  const DeckShape &shape = ShapeOf(deck);
  return (CARDS_PER_SUIT - shape.lowestRank) * SUIT_COUNT +
         (shape.jokers ? JOKERS_PER_DECK : 0);
}

int CardsInShoe(const CardDeal &deal) { return CardsInDeck(deal.deck) * deal.deckCount; }

long long CardsDealt(const CardDeal &deal) {
  return static_cast<long long>(deal.hands) * deal.cardsPerHand;
}

CardDeal CardDealOf(const OutputSettings &settings) {
  CardDeal deal;
  deal.deck = (settings.cardDeck >= 0 && settings.cardDeck < CARD_DECK_COUNT)
                  ? settings.cardDeck
                  : CARD_DECK_STANDARD;
  deal.deckCount =
      std::clamp(settings.cardDeckCount, AppConfig::CARD_MIN_DECKS, AppConfig::CARD_MAX_DECKS);
  deal.hands = settings.cardHands;
  deal.cardsPerHand = settings.cardsPerHand;
  deal.suitSymbols = settings.cardSuitSymbols;
  deal.sortHands = settings.cardSortHands;
  return deal;
}

std::string CardDealError(const OutputSettings &settings) {
  if (settings.outputFormat != FORMAT_DEAL_CARDS)
    return "";
  const CardDeal deal = CardDealOf(settings);
  if (deal.hands < 1 || deal.cardsPerHand < 1)
    return "Deal at least 1 card to at least 1 hand.";
  const long long dealt = CardsDealt(deal);
  const int shoe = CardsInShoe(deal);
  if (dealt > shoe)
    return std::to_string(deal.hands) + " hands of " + std::to_string(deal.cardsPerHand) +
           " cards need " + std::to_string(dealt) + " cards, and the deck has " +
           std::to_string(shoe) + ". Deal fewer cards or add a deck.";
  return "";
}

double CardDealBits(const CardDeal &deal) {
  const long long dealt = CardsDealt(deal);
  const int shoe = CardsInShoe(deal);
  if (dealt < 1 || dealt > shoe)
    return 0.0;
  const auto log2Factorial = [](double value) { return std::lgamma(value + 1.0) / std::log(2.0); };
  return log2Factorial(shoe) - log2Factorial(static_cast<double>(shoe - dealt));
}

bool CardItemsSpanLines(const OutputSettings &settings) {
  return settings.outputFormat == FORMAT_DEAL_CARDS && settings.cardHands > 1;
}

std::string CardName(uint8_t card, bool suitSymbols) {
  if (card >= FIRST_JOKER_CARD)
    return JOKER_NAME;
  const uint8_t suit = card / CARDS_PER_SUIT;
  const uint8_t rank = card % CARDS_PER_SUIT;
  return std::string(RANK_NAMES[rank]) + (suitSymbols ? SUIT_SYMBOLS[suit] : SUIT_LETTERS[suit]);
}

static int HandOrder(uint8_t card) {
  if (card >= FIRST_JOKER_CARD)
    return card;
  const int suit = card / CARDS_PER_SUIT;
  const int rank = card % CARDS_PER_SUIT;
  return (SUIT_COUNT - 1 - suit) * CARDS_PER_SUIT + (CARDS_PER_SUIT - 1 - rank);
}

static std::vector<uint8_t> BuildShoe(const CardDeal &deal) {
  const DeckShape &shape = ShapeOf(deal.deck);
  std::vector<uint8_t> shoe;
  shoe.reserve(static_cast<size_t>(CardsInShoe(deal)));
  for (int copy = 0; copy < deal.deckCount; copy++) {
    for (uint8_t suit = 0; suit < SUIT_COUNT; suit++) {
      for (uint8_t rank = shape.lowestRank; rank < CARDS_PER_SUIT; rank++)
        shoe.push_back(static_cast<uint8_t>(suit * CARDS_PER_SUIT + rank));
    }
    if (shape.jokers) {
      for (int joker = 0; joker < JOKERS_PER_DECK; joker++)
        shoe.push_back(static_cast<uint8_t>(FIRST_JOKER_CARD + joker));
    }
  }
  return shoe;
}

static void AppendText(std::vector<char> &output, std::string_view text) {
  Crypto::ReserveWithoutLeavingCopies(output, text.size());
  output.insert(output.end(), text.begin(), text.end());
}

std::vector<char> DealCards(UniformDraws &draws, const CardDeal &deal,
                            std::vector<uint8_t> &binaryValue) {
  const long long dealtCount = CardsDealt(deal);
  if (deal.hands < 1 || deal.cardsPerHand < 1 || dealtCount > CardsInShoe(deal))
    throw std::runtime_error("Deal Cards: the deck doesn't have enough cards for this deal.");
  const size_t dealt = static_cast<size_t>(dealtCount);
  const size_t cardsPerHand = static_cast<size_t>(deal.cardsPerHand);

  binaryValue.clear();
  std::vector<uint8_t> shoe = BuildShoe(deal);
  std::vector<char> output;
  try {
    for (size_t i = 0; i < dealt; i++) {
      if ((i & CARD_CANCEL_CHECK_MASK) == 0)
        ThrowIfGenerationCancelled();
      const size_t pick = i + static_cast<size_t>(draws.Below(shoe.size() - i));
      std::swap(shoe[i], shoe[pick]);
    }

    Crypto::ReserveWithoutLeavingCopies(binaryValue, dealt);
    for (int hand = 0; hand < deal.hands; hand++) {
      const auto handBegin = shoe.begin() + static_cast<std::ptrdiff_t>(hand * cardsPerHand);
      const auto handEnd = handBegin + static_cast<std::ptrdiff_t>(cardsPerHand);
      if (deal.sortHands)
        std::sort(handBegin, handEnd,
                  [](uint8_t a, uint8_t b) { return HandOrder(a) < HandOrder(b); });
      if (deal.hands > 1) {
        if (hand > 0)
          AppendText(output, "\n");
        AppendText(output, "Hand " + std::to_string(hand + 1) + ": ");
      }
      for (auto card = handBegin; card != handEnd; ++card) {
        if (card != handBegin)
          AppendText(output, " ");
        AppendText(output, CardName(*card, deal.suitSymbols));
        binaryValue.push_back(*card);
      }
    }
  } catch (...) {
    Crypto::SecureClearVector(shoe);
    Crypto::SecureClearVector(output);
    Crypto::SecureClearVector(binaryValue);
    throw;
  }
  Crypto::SecureClearVector(shoe);
  return output;
}

}
