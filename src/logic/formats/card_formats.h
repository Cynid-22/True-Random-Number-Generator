#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "../../core/output_settings.h"
#include "uniform_draw.h"

namespace CSPRNG {

inline constexpr uint8_t CARDS_PER_SUIT = 13;
inline constexpr uint8_t SUIT_COUNT = 4;
inline constexpr uint8_t FIRST_JOKER_CARD = CARDS_PER_SUIT * SUIT_COUNT;

struct CardDeal {
  int deck = CARD_DECK_STANDARD;
  int deckCount = 1;
  int hands = 1;
  int cardsPerHand = 5;
  bool suitSymbols = true;
  bool sortHands = false;
};

const char *CardDeckName(int deck);

int CardsInDeck(int deck);

int CardsInShoe(const CardDeal &deal);

long long CardsDealt(const CardDeal &deal);

CardDeal CardDealOf(const OutputSettings &settings);

std::string CardDealError(const OutputSettings &settings);

double CardDealBits(const CardDeal &deal);

bool CardItemsSpanLines(const OutputSettings &settings);

std::string CardName(uint8_t card, bool suitSymbols);

std::vector<char> DealCards(UniformDraws &draws, const CardDeal &deal,
                            std::vector<uint8_t> &binaryValue);

}
