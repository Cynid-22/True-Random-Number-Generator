#include "format_options.h"
#include "../../core/app_state.h"
#include "../../logic/formats/card_formats.h"
#include "../../logic/formats/dice_formats.h"
#include "../widgets.h"
#include "imgui.h"
#include <algorithm>
#include <cstring>
#include <string>

struct DicePreset {
  const char *notation;
  const char *description;
};

static const DicePreset DICE_PRESETS[] = {
    {"d6", "one six-sided die"},
    {"2d6", "two six-sided dice"},
    {"3d6", "three six-sided dice"},
    {"d20", "one twenty-sided die"},
    {"3d6+2", "three d6 plus 2"},
    {"2d20kh1", "two d20, keep the highest"},
    {"2d20kl1", "two d20, keep the lowest"},
    {"4d6dl1", "four d6, drop the lowest"},
    {"d%", "percentile, 1 to 100"},
    {"4dF", "Fudge dice, -4 to +4"},
    {"3d6!", "exploding: a 6 adds another die"},
    {"d6r1", "a 1 never stands"},
    {"2d6ro<3", "reroll a 1 or 2 once"},
    {"10d10>=8", "count the dice showing 8 or more"},
};

static const char DICE_NOTATION_HELP[] =
    "NdS rolls N dice with S sides (N is 1 if left out): 3d6, d20.\n"
    "d% is a 1 to 100 die. dF is a Fudge die: -1, 0 or +1.\n"
    "Join dice and whole numbers with + and -: 3d6+2, d20-1, 2d8+d6.\n"
    "\n"
    "kN or khN keeps the N highest dice, klN the N lowest: 2d20kh1.\n"
    "dN or dlN drops the N lowest dice, dhN the N highest: 4d6dl1.\n"
    "! adds another die whenever a die shows its top face: 3d6!.\n"
    "  !>=5 or !5 picks the faces that explode.\n"
    "rN means face N never stands: r1, r<3. The die is drawn from the\n"
    "  other faces, the same as rerolling until it shows one of them.\n"
    "roN rerolls face N once and keeps the second roll: 2d6ro<3.\n"
    "A target after the dice counts the dice that meet it instead of\n"
    "  adding them: 10d10>=8. After ! or r, a comparison belongs to them,\n"
    "  so give them their own face first: 10d10!10>=8, 10d10r1>=8.\n"
    "Targets and faces use =, <, <=, > or >=; a bare number means =.\n"
    "\n"
    "In the output, (x) is a die that doesn't count (dropped, or the\n"
    "first roll of a reroll), x! made another die, x* met the target.\n"
    "Each die is one uniform draw, the same rejection sampling as\n"
    "Integer Range.";

static const char SUIT_SYMBOLS_LABEL[] =
    "Suit symbols (\xE2\x99\xA0 \xE2\x99\xA5 \xE2\x99\xA6 \xE2\x99\xA3)";

static std::string PresetLabel(const DicePreset &preset) {
  return std::string(preset.notation) + "   (" + preset.description + ")";
}

static void SetDiceNotation(const char *notation) {
  std::vector<char> &buffer = g_state.diceNotation;
  std::fill(buffer.begin(), buffer.end(), '\0');
  const size_t length = std::min(strlen(notation), buffer.size() - 1);
  std::copy(notation, notation + length, buffer.begin());
}

static bool RenderDicePresets() {
  float widest = 0.0f;
  for (const DicePreset &preset : DICE_PRESETS)
    widest = std::max(widest, ImGui::CalcTextSize(PresetLabel(preset).c_str()).x);

  bool changed = false;
  ImGui::SetNextItemWidth(ComboWidthForText(ImGui::CalcTextSize("Common rolls").x));
  if (ImGui::BeginCombo("##DicePresets", "Common rolls", ImGuiComboFlags_HeightLargest)) {
    for (const DicePreset &preset : DICE_PRESETS) {
      if (ImGui::Selectable(PresetLabel(preset).c_str(), false, 0, ImVec2(widest, 0.0f))) {
        SetDiceNotation(preset.notation);
        changed = true;
      }
    }
    ImGui::EndCombo();
  }
  return changed;
}

static std::string DiceRangeText(const CSPRNG::DiceRange &range) {
  if (range.noLowest && range.noHighest)
    return "any whole number";
  if (range.noHighest)
    return std::to_string(range.lowest) + " or more";
  if (range.noLowest)
    return std::to_string(range.highest) + " or less";
  if (range.lowest == range.highest)
    return "always " + std::to_string(range.lowest);
  return std::to_string(range.lowest) + " to " + std::to_string(range.highest);
}

static void RenderDiceTotalRow() {
  const CSPRNG::DiceRoll roll = CSPRNG::ParseDiceNotation(CSPRNG::DiceNotationOf(g_state));
  BeginOptionRow("Total:", false);
  if (!roll.error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
    ImGui::TextWrapped("%s", roll.error.c_str());
    ImGui::PopStyleColor();
    return;
  }
  ImGui::TextColored(UiColor::Highlight, "%s", DiceRangeText(CSPRNG::DiceRangeOf(roll)).c_str());
  ImGui::SameLine();
  ImGui::TextDisabled("(%.1f random bits per roll)", CSPRNG::DiceBits(roll));
}

bool RenderDiceOptions() {
  bool changed = false;
  BeginOptionRow("Dice:");
  ImGui::SetNextItemWidth(230);
  if (ImGui::InputText("##DiceNotation", g_state.diceNotation.data(),
                       g_state.diceNotation.size()))
    changed = true;
  ImGui::SameLine();
  if (RenderDicePresets())
    changed = true;
  HelpMarker(DICE_NOTATION_HELP);

  RenderDiceTotalRow();

  BeginOptionRow("Show:");
  ImGui::Checkbox("Each die", &g_state.diceShowRolls);
  ImGui::SameLine();
  ImGui::TextDisabled("%s", g_state.diceShowRolls ? "(13 = [4, 1, 6] + 2)" : "(13)");
  return changed;
}

bool RenderCoinOptions() {
  bool changed = false;
  BeginOptionRow("Flips per item:");
  ImGui::SetNextItemWidth(230);
  if (ImGui::InputInt("##CoinFlips", &g_state.coinFlipsPerItem))
    changed = true;
  g_state.coinFlipsPerItem = std::clamp(g_state.coinFlipsPerItem, AppConfig::COIN_MIN_FLIPS,
                                        AppConfig::COIN_MAX_FLIPS);

  float widest = 0.0f;
  for (int style = 0; style < COIN_STYLE_COUNT; style++)
    widest = std::max(widest, ImGui::CalcTextSize(CSPRNG::CoinStyleName(style)).x);

  BeginOptionRow("Show as:");
  ImGui::SetNextItemWidth(ComboWidthForText(widest));
  if (ImGui::BeginCombo("##CoinStyle", CSPRNG::CoinStyleName(g_state.coinStyle))) {
    for (int style = 0; style < COIN_STYLE_COUNT; style++) {
      const bool selected = (style == g_state.coinStyle);
      if (ImGui::Selectable(CSPRNG::CoinStyleName(style), selected))
        g_state.coinStyle = style;
      if (selected)
        ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  ImGui::Checkbox("Count heads and tails", &g_state.coinShowTally);
  return changed;
}

static bool RenderDeckRow() {
  float widest = 0.0f;
  for (int deck = 0; deck < CARD_DECK_COUNT; deck++)
    widest = std::max(widest, ImGui::CalcTextSize(CSPRNG::CardDeckName(deck)).x);

  bool changed = false;
  BeginOptionRow("Deck:");
  ImGui::SetNextItemWidth(ComboWidthForText(widest));
  if (ImGui::BeginCombo("##CardDeck", CSPRNG::CardDeckName(g_state.cardDeck))) {
    for (int deck = 0; deck < CARD_DECK_COUNT; deck++) {
      const bool selected = (deck == g_state.cardDeck);
      if (ImGui::Selectable(CSPRNG::CardDeckName(deck), selected) && !selected) {
        g_state.cardDeck = deck;
        changed = true;
      }
      if (selected)
        ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  ImGui::TextUnformatted("Decks:");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(120);
  if (ImGui::InputInt("##CardDeckCount", &g_state.cardDeckCount))
    changed = true;
  g_state.cardDeckCount = std::clamp(g_state.cardDeckCount, AppConfig::CARD_MIN_DECKS,
                                     AppConfig::CARD_MAX_DECKS);
  return changed;
}

static bool RenderDealRows() {
  const int shoe = CSPRNG::CardsInShoe(CSPRNG::CardDealOf(g_state));
  bool changed = false;

  BeginOptionRow("Hands:");
  ImGui::SetNextItemWidth(230);
  if (ImGui::InputInt("##CardHands", &g_state.cardHands))
    changed = true;
  g_state.cardHands = std::clamp(g_state.cardHands, 1, shoe);

  BeginOptionRow("Cards per hand:");
  ImGui::SetNextItemWidth(230);
  if (ImGui::InputInt("##CardsPerHand", &g_state.cardsPerHand))
    changed = true;
  g_state.cardsPerHand = std::clamp(g_state.cardsPerHand, 1, shoe / g_state.cardHands);
  ImGui::SameLine();
  ImGui::TextDisabled("(%lld of %d cards dealt)", CSPRNG::CardsDealt(CSPRNG::CardDealOf(g_state)),
                      shoe);
  return changed;
}

bool RenderCardOptions() {
  bool changed = RenderDeckRow();
  if (RenderDealRows())
    changed = true;

  BeginOptionRow("Cards:");
  ImGui::Checkbox(SUIT_SYMBOLS_LABEL, &g_state.cardSuitSymbols);
  ImGui::SameLine();
  ImGui::Checkbox("Sort each hand", &g_state.cardSortHands);
  HelpMarker("Each deal starts from a freshly shuffled deck: every card dealt is one\n"
             "uniform draw from the cards left, the same rejection sampling as\n"
             "Shuffle List. Sort each hand orders a hand by suit, then rank.");
  return changed;
}
