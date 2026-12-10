#include "format_options.h"
#include "../../core/app_state.h"
#include "../../logic/formats/character_minimums.h"
#include "../../logic/formats/text_formats.h"
#include "../../logic/word_lists.h"
#include "../widgets.h"
#include "imgui.h"
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <numeric>
#include <string>

static constexpr float CHARACTER_MINIMUM_SLIDER_MIN_WIDTH = 110.0f;
static constexpr float CHARACTER_MINIMUM_SLIDER_MAX_WIDTH = 230.0f;
static constexpr int NO_CATEGORY = -1;
static constexpr double STRENGTH_UNAVAILABLE = -1.0;
static constexpr float EXCLUDED_INPUT_WIDTH = 150.0f;

static bool &IncludeFlag(int category) {
  switch (category) {
  case CHARACTER_NUMBERS:
    return g_state.includeNumbers;
  case CHARACTER_UPPERCASE:
    return g_state.includeUppercase;
  case CHARACTER_LOWERCASE:
    return g_state.includeLowercase;
  default:
    return g_state.includeSpecial;
  }
}

static int TickedMinimumTotal() {
  int total = 0;
  for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
    if (IncludeFlag(category))
      total += g_state.randomCharactersMinimums[category];
  }
  return total;
}

static bool FitMinimumsToLength(int draggedCategory) {
  std::array<int, CHARACTER_CATEGORY_COUNT> &minimums =
      g_state.randomCharactersMinimums;
  const int sliderMaximum =
      std::min(g_state.randomCharactersLength,
               AppConfig::RANDOM_CHARACTERS_MAX_LENGTH_WITH_MINIMUMS);
  bool changed = false;
  for (int &minimum : minimums) {
    const int clamped = std::clamp(minimum, 0, sliderMaximum);
    changed |= clamped != minimum;
    minimum = clamped;
  }

  int excess = TickedMinimumTotal() - g_state.randomCharactersLength;
  while (excess > 0) {
    int largestOther = NO_CATEGORY;
    for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
      if (category == draggedCategory || !IncludeFlag(category) ||
          minimums[category] == 0)
        continue;
      if (largestOther == NO_CATEGORY ||
          minimums[category] >= minimums[largestOther])
        largestOther = category;
    }
    const int reduced = largestOther != NO_CATEGORY ? largestOther : draggedCategory;
    if (reduced == NO_CATEGORY)
      break;
    const int step = largestOther != NO_CATEGORY ? 1 : excess;
    minimums[reduced] -= step;
    excess -= step;
    changed = true;
  }
  return changed;
}

static bool RenderCharacterMinimums(bool lengthBeingEdited, bool &sliderBeingDragged) {
  static const char *const MINIMUM_SLIDER_LABELS[CHARACTER_CATEGORY_COUNT] = {
      "0-9##MinimumNumbers", "A-Z##MinimumUppercase", "a-z##MinimumLowercase",
      "Special##MinimumSpecial"};
  const int sliderMaximum =
      std::min(g_state.randomCharactersLength,
               AppConfig::RANDOM_CHARACTERS_MAX_LENGTH_WITH_MINIMUMS);
  const bool minimumsApply =
      CSPRNG::CharacterMinimumsApplyToLength(g_state.randomCharactersLength);
  int draggedCategory = NO_CATEGORY;
  sliderBeingDragged = false;

  BeginOptionRow("At least:");
  const ImGuiStyle &style = ImGui::GetStyle();
  float labelsWidth = 0.0f;
  for (const char *label : MINIMUM_SLIDER_LABELS)
    labelsWidth += ImGui::CalcTextSize(label, nullptr, true).x +
                   style.ItemInnerSpacing.x + style.ItemSpacing.x;
  const float helpWidth = ImGui::CalcTextSize("(?)").x + style.ItemSpacing.x;
  const float availableWidth = ImGui::GetContentRegionAvail().x - helpWidth;
  int slidersPerLine = CHARACTER_CATEGORY_COUNT;
  float sliderWidth = (availableWidth - labelsWidth) / CHARACTER_CATEGORY_COUNT;
  if (sliderWidth < CHARACTER_MINIMUM_SLIDER_MIN_WIDTH) {
    slidersPerLine = CHARACTER_CATEGORY_COUNT / 2;
    sliderWidth = (availableWidth - labelsWidth / 2) / slidersPerLine;
  }
  sliderWidth = std::clamp(sliderWidth, CHARACTER_MINIMUM_SLIDER_MIN_WIDTH,
                           CHARACTER_MINIMUM_SLIDER_MAX_WIDTH);

  for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
    if (category % slidersPerLine != 0)
      ImGui::SameLine();
    ImGui::BeginDisabled(!IncludeFlag(category) || !minimumsApply);
    ImGui::SetNextItemWidth(sliderWidth);
    if (ImGui::SliderInt(MINIMUM_SLIDER_LABELS[category],
                         &g_state.randomCharactersMinimums[category], 0,
                         sliderMaximum, "%d", ImGuiSliderFlags_AlwaysClamp))
      draggedCategory = category;
    sliderBeingDragged |= ImGui::IsItemActive();
    ImGui::EndDisabled();
    if (category == CHARACTER_CATEGORY_COUNT - 1)
      HelpMarker(
          ("Each result has at least this many characters from each ticked "
           "set.\nThe minimums add up to at most the length: raising one "
           "lowers the largest of the others.\nEvery result that meets the "
           "minimums is equally likely.\nMinimums work with lengths up to " +
           std::to_string(AppConfig::RANDOM_CHARACTERS_MAX_LENGTH_WITH_MINIMUMS) +
           " characters; longer lengths turn them off.")
              .c_str());
  }
  const bool fitted =
      minimumsApply && !lengthBeingEdited && FitMinimumsToLength(draggedCategory);
  return draggedCategory != NO_CATEGORY || fitted;
}

static double CachedMinimumsBits(const CSPRNG::CharacterRules &rules,
                                 bool settingsBeingEdited, double &removedBits) {
  static CSPRNG::CharacterRules cachedRules;
  static double cachedBits = STRENGTH_UNAVAILABLE;
  static double cachedRemovedBits = 0.0;
  static bool cached = false;
  const bool sameRules = cached && rules.length == cachedRules.length &&
                         rules.included == cachedRules.included &&
                         rules.minimums == cachedRules.minimums &&
                         rules.useCustomSet == cachedRules.useCustomSet &&
                         rules.customSet == cachedRules.customSet &&
                         rules.excludeLookAlikes == cachedRules.excludeLookAlikes &&
                         rules.excluded == cachedRules.excluded;
  if (!sameRules && !settingsBeingEdited) {
    try {
      cachedBits = CSPRNG::CharacterMinimumsSampler(rules).Bits();
      cachedRemovedBits =
          std::max(0.0, CSPRNG::UnrestrictedCharacterBits(rules) - cachedBits);
    } catch (...) {
      cachedBits = STRENGTH_UNAVAILABLE;
    }
    cachedRules = rules;
    cached = true;
  }
  removedBits = cachedRemovedBits;
  return cachedBits;
}

static void RenderCharacterMinimumsStrength(bool settingsBeingEdited) {
  const CSPRNG::CharacterRules rules = CSPRNG::CharacterRulesOf(g_state);
  const bool minimumsApply = CSPRNG::CharacterMinimumsApplyToLength(rules.length);
  if ((minimumsApply && !CSPRNG::HasCharacterMinimums(rules)) ||
      !CSPRNG::CharacterPoolError(rules).empty())
    return;

  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(0);
  ImGui::TableSetColumnIndex(1);
  if (!minimumsApply) {
    ImGui::TextColored(UiColor::LabelText,
                       "Minimums are off: they work with lengths up to %d.",
                       AppConfig::RANDOM_CHARACTERS_MAX_LENGTH_WITH_MINIMUMS);
    return;
  }
  const std::string rulesError = CSPRNG::CharacterRulesError(rules);
  if (!rulesError.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
    ImGui::TextWrapped("%s", rulesError.c_str());
    ImGui::PopStyleColor();
    return;
  }
  double removedBits = 0.0;
  const double bits = CachedMinimumsBits(rules, settingsBeingEdited, removedBits);
  if (bits < 0.0)
    return;
  ImGui::TextColored(UiColor::LabelText,
                     "(%.1f bits of choices; the minimums remove %.2f bits)",
                     bits, removedBits);
}

static void StartCustomSetFromTickedSets() {
  std::vector<char> &buffer = g_state.randomCharactersCustomSet;
  if (buffer.empty() || buffer[0] != '\0')
    return;
  CSPRNG::CharacterRules tickedSets = CSPRNG::CharacterRulesOf(g_state);
  tickedSets.useCustomSet = false;
  tickedSets.excludeLookAlikes = false;
  tickedSets.excluded.clear();
  const std::string characters = CSPRNG::CharacterPool(tickedSets);
  const size_t length = std::min(characters.size(), buffer.size() - 1);
  std::copy(characters.begin(), characters.begin() + length, buffer.begin());
}

static bool RenderCharacterSourceRow() {
  bool changed = false;
  BeginOptionRow("Pick from:");
  if (ImGui::RadioButton("Standard sets", !g_state.randomCharactersUseCustomSet)) {
    g_state.randomCharactersUseCustomSet = false;
    changed = true;
  }
  ImGui::SameLine();
  if (ImGui::RadioButton("Custom set", g_state.randomCharactersUseCustomSet)) {
    if (!g_state.randomCharactersUseCustomSet)
      StartCustomSetFromTickedSets();
    g_state.randomCharactersUseCustomSet = true;
    changed = true;
  }
  HelpMarker("Standard sets: tick 0-9, A-Z, a-z and Special, with optional "
             "minimums.\nCustom set: type the exact characters to pick from, "
             "each once\n(printable ASCII, no spaces). Minimums are off.");
  return changed;
}

static bool RenderStandardSetsRow() {
  bool changed = false;
  BeginOptionRow("Include:");
  if (ImGui::Checkbox("0-9", &g_state.includeNumbers))
    changed = true;
  ImGui::SameLine();
  if (ImGui::Checkbox("A-Z", &g_state.includeUppercase))
    changed = true;
  ImGui::SameLine();
  if (ImGui::Checkbox("a-z", &g_state.includeLowercase))
    changed = true;
  ImGui::SameLine();
  if (ImGui::Checkbox("Special", &g_state.includeSpecial))
    changed = true;
  ImGui::SameLine();
  ImGui::TextDisabled("%s", "(!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~)");
  return changed;
}

static bool RenderCustomSetRow() {
  BeginOptionRow("Custom set:");
  ImGui::SetNextItemWidth(-FLT_MIN);
  return ImGui::InputText("##CustomCharacterSet",
                          g_state.randomCharactersCustomSet.data(),
                          g_state.randomCharactersCustomSet.size(),
                          ImGuiInputTextFlags_CharsNoBlank);
}

static std::string LookAlikeCheckboxLabel() {
  std::string label = "Look-alikes (";
  for (const char *character = CSPRNG::LookAlikeCharacters(); *character != '\0';
       character++) {
    if (character != CSPRNG::LookAlikeCharacters())
      label += ' ';
    label += *character;
  }
  return label + ")##ExcludeLookAlikes";
}

static bool RenderExcludeRow() {
  bool changed = false;
  BeginOptionRow("Exclude:");
  static const std::string lookAlikeLabel = LookAlikeCheckboxLabel();
  if (ImGui::Checkbox(lookAlikeLabel.c_str(),
                      &g_state.randomCharactersExcludeLookAlikes))
    changed = true;
  ImGui::SameLine();
  ImGui::TextUnformatted("Also:");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(EXCLUDED_INPUT_WIDTH);
  if (ImGui::InputTextWithHint("##ExcludedCharacters", "characters to leave out",
                               g_state.randomCharactersExcluded.data(),
                               g_state.randomCharactersExcluded.size(),
                               ImGuiInputTextFlags_CharsNoBlank))
    changed = true;
  HelpMarker("These characters are never picked, whichever sets are in use.\n"
             "Type each one to leave out, for example {}[]|`'\" for passwords\n"
             "that must be typed or read aloud.");
  return changed;
}

static void RenderCharacterPool() {
  const CSPRNG::CharacterRules rules = CSPRNG::CharacterRulesOf(g_state);
  if (!CSPRNG::CharacterPoolIsCustomized(rules))
    return;
  BeginOptionRow("Pool:", false);
  const std::string error = CSPRNG::CharacterPoolError(rules);
  if (!error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
    ImGui::TextWrapped("%s", error.c_str());
    ImGui::PopStyleColor();
    return;
  }
  const std::string pool = CSPRNG::CharacterPool(rules);
  ImGui::TextDisabled("%llu characters, %.2f bits each:",
                      (unsigned long long)pool.size(),
                      std::log2(static_cast<double>(pool.size())));
  ImGui::SameLine();
  ImGui::TextWrapped("%s", pool.c_str());
}

bool RenderRandomCharactersOptions() {
  bool changed = false;

  BeginOptionRow("Length:");
  ImGui::SetNextItemWidth(230);
  if (ImGui::InputInt("##CustomLen", &g_state.randomCharactersLength)) {
    changed = true;
  }
  const bool lengthBeingEdited = ImGui::IsItemActive();
  g_state.randomCharactersLength = std::clamp(g_state.randomCharactersLength,
                                              AppConfig::RANDOM_CHARACTERS_MIN_LENGTH,
                                              AppConfig::RANDOM_CHARACTERS_MAX_LENGTH);

  changed |= RenderCharacterSourceRow();
  if (g_state.randomCharactersUseCustomSet)
    changed |= RenderCustomSetRow();
  else
    changed |= RenderStandardSetsRow();
  changed |= RenderExcludeRow();
  RenderCharacterPool();

  if (!g_state.randomCharactersUseCustomSet) {
    bool sliderBeingDragged = false;
    if (RenderCharacterMinimums(lengthBeingEdited, sliderBeingDragged))
      changed = true;
    RenderCharacterMinimumsStrength(lengthBeingEdited || sliderBeingDragged);
  }

  return changed;
}

static constexpr float WORD_LIST_TOOLTIP_WIDTH_EM = 28.0f;

static const WordLists::WordList &SelectedWordList() {
  return WordLists::Get(g_state.passphraseWordList);
}

static std::string WordListLabel(const WordLists::WordList &wordList) {
  if (!wordList.IsUsable())
    return std::string(wordList.name) + " (unavailable)";
  return std::string(wordList.name) + " (" +
         WithThousandsSeparators(wordList.words.size()) + " words)";
}

static void RenderWordListTooltip(const WordLists::WordList &wordList) {
  if (!ImGui::BeginItemTooltip())
    return;
  ImGui::PushTextWrapPos(ImGui::GetFontSize() * WORD_LIST_TOOLTIP_WIDTH_EM);
  if (wordList.IsUsable()) {
    ImGui::Text("%.2f bits per word, %llu-%llu characters per word",
                wordList.bitsPerWord,
                (unsigned long long)wordList.shortestWordLength,
                (unsigned long long)wordList.longestWordLength);
    ImGui::TextWrapped("Characters: %s", wordList.characters.c_str());
    ImGui::Spacing();
    ImGui::TextWrapped("%s", wordList.usage);
  } else {
    ImGui::TextWrapped("%s", wordList.loadError.c_str());
  }
  ImGui::PopTextWrapPos();
  ImGui::EndTooltip();
}

static std::array<int, WORD_LIST_COUNT> WordListIdsByWordCount() {
  std::array<int, WORD_LIST_COUNT> wordListIds{};
  std::iota(wordListIds.begin(), wordListIds.end(), 0);
  std::stable_sort(wordListIds.begin(), wordListIds.end(), [](int left, int right) {
    const WordLists::WordList &leftList = WordLists::Get(left);
    const WordLists::WordList &rightList = WordLists::Get(right);
    if (leftList.IsUsable() != rightList.IsUsable())
      return leftList.IsUsable();
    return leftList.words.size() < rightList.words.size();
  });
  return wordListIds;
}

static bool RenderWordListSelector() {
  bool changed = false;
  const WordLists::WordList &selectedList = SelectedWordList();

  BeginOptionRow("Word list:");
  float labelWidth = 0.0f;
  for (int wordListId = 0; wordListId < WORD_LIST_COUNT; wordListId++)
    labelWidth = std::max(
        labelWidth,
        ImGui::CalcTextSize(WordListLabel(WordLists::Get(wordListId)).c_str()).x);
  ImGui::SetNextItemWidth(ComboWidthForText(labelWidth));

  const std::string preview = WordListLabel(selectedList);
  if (ImGui::BeginCombo("##WordList", preview.c_str())) {
    for (const int wordListId : WordListIdsByWordCount()) {
      const WordLists::WordList &wordList = WordLists::Get(wordListId);
      const bool selected = (&wordList == &selectedList);
      const ImGuiSelectableFlags flags =
          wordList.IsUsable() ? ImGuiSelectableFlags_None
                              : ImGuiSelectableFlags_Disabled;
      if (ImGui::Selectable(WordListLabel(wordList).c_str(), selected, flags) &&
          !selected) {
        g_state.passphraseWordList = wordListId;
        changed = true;
      }
      RenderWordListTooltip(wordList);
      if (selected)
        ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }
  HelpMarker("Hover a list in the menu to compare them.\n"
             "Every word is picked uniformly at random. More bits per word\n"
             "means fewer words for the same strength.");
  return changed;
}

static void RenderWordListDescription() {
  const WordLists::WordList &wordList = SelectedWordList();

  BeginOptionRow("About:", false);
  ImGui::TextWrapped("%s", wordList.usage);
  if (wordList.IsUsable()) {
    ImGui::TextDisabled("Length:");
    ImGui::SameLine();
    ImGui::Text("%llu-%llu characters per word",
                (unsigned long long)wordList.shortestWordLength,
                (unsigned long long)wordList.longestWordLength);
    InlineDivider();
    ImGui::TextDisabled("Characters:");
    ImGui::SameLine();
    ImGui::TextWrapped("%s", wordList.characters.c_str());
  }
  if (wordList.warning) {
    ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
    ImGui::TextWrapped("%s", wordList.warning);
    ImGui::PopStyleColor();
  }
}

static void RenderPassphraseStrength() {
  const WordLists::WordList &wordList = SelectedWordList();

  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(0);
  ImGui::TableSetColumnIndex(1);
  if (!wordList.IsUsable()) {
    ImGui::PushStyleColor(ImGuiCol_Text, UiColor::StatusUnavailable);
    ImGui::TextWrapped("%s", wordList.loadError.c_str());
    ImGui::PopStyleColor();
    return;
  }
  const int wordCount = g_state.passphraseWordCount;
  const int numberCount = g_state.passphraseNumberCount;
  std::string parts =
      std::to_string(wordCount) + (wordCount == 1 ? " word" : " words");
  if (numberCount > 0)
    parts += " + " + std::to_string(numberCount) +
             (numberCount == 1 ? " number" : " numbers");
  const double totalBits = wordCount * wordList.bitsPerWord +
                           CSPRNG::PassphraseNumberBits(wordCount, numberCount);
  ImGui::TextColored(UiColor::LabelText,
                     "(%s: %s words, %.2f bits/word; %s = %.1f bits of "
                     "choices)",
                     wordList.name,
                     WithThousandsSeparators(wordList.words.size()).c_str(),
                     wordList.bitsPerWord, parts.c_str(), totalBits);
  if (totalBits > AppConfig::SECURITY_STRENGTH_BITS)
    HelpMarker(SECURITY_STRENGTH_NOTE);
}

static bool ListUsesDigits(const WordLists::WordList &wordList) {
  for (char digit = '0'; digit <= '9'; digit++) {
    if (wordList.usesCharacter[static_cast<unsigned char>(digit)])
      return true;
  }
  return false;
}

static bool SeparatorIsEmptyOrOneRepeatedDigit() {
  const char *separator = g_state.passphraseSeparator.data();
  for (const char *character = separator; *character != '\0'; character++) {
    if (*character < '0' || *character > '9' || *character != separator[0])
      return false;
  }
  return true;
}

static void RenderNumberWarning() {
  const WordLists::WordList &wordList = SelectedWordList();
  if (!wordList.IsUsable() || g_state.passphraseNumberCount == 0)
    return;
  ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
  if (ListUsesDigits(wordList))
    ImGui::TextWrapped("Some words in this list contain digits, so an added "
                       "number may look like part of a word and some "
                       "passphrases may be read more than one way (fewer bits "
                       "than shown).");
  if (SeparatorIsEmptyOrOneRepeatedDigit())
    ImGui::TextWrapped("With this separator, a number between two words reads "
                       "the same at the end of one word as at the start of the "
                       "next, so some passphrases may be read more than one way "
                       "(fewer bits than shown). Use a separator such as - or "
                       "a space.");
  ImGui::PopStyleColor();
}

static bool PassphraseCanContain(const WordLists::WordList &wordList, char character) {
  const unsigned char code = static_cast<unsigned char>(character);
  const unsigned char caseOffset = 'a' - 'A';
  if (code >= 'A' && code <= 'Z')
    return g_state.passphraseCase != PASSPHRASE_LOWERCASE &&
           (wordList.usesCharacter[code] || wordList.usesCharacter[code + caseOffset]);
  if (code >= 'a' && code <= 'z')
    return g_state.passphraseCase != PASSPHRASE_UPPERCASE &&
           (wordList.usesCharacter[code] || wordList.usesCharacter[code - caseOffset]);
  return wordList.usesCharacter[code];
}

static void RenderSeparatorWarning() {
  const WordLists::WordList &wordList = SelectedWordList();
  if (!wordList.IsUsable() || wordList.noWordStartsAnother)
    return;

  const char *separator = g_state.passphraseSeparator.data();
  char sharedCharacter = '\0';
  for (const char *character = separator; *character != '\0'; character++) {
    if (PassphraseCanContain(wordList, *character)) {
      sharedCharacter = *character;
      break;
    }
  }
  if (separator[0] != '\0' && sharedCharacter == '\0')
    return;

  ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
  if (separator[0] == '\0')
    ImGui::TextWrapped("No separator: with this list some passphrases may "
                       "split into words in more than one way, so they may "
                       "hold fewer bits than shown. Add a separator.");
  else
    ImGui::TextWrapped("Words in this list contain \"%c\", so the separator "
                       "may not always mark where a word ends and some "
                       "passphrases may be read more than one way (fewer bits "
                       "than shown). Use a character the list doesn't use, "
                       "such as a space.",
                       sharedCharacter);
  ImGui::PopStyleColor();
}

bool RenderPassphraseOptions() {
  bool changed = RenderWordListSelector();
  RenderWordListDescription();

  BeginOptionRow("Word count:");
  ImGui::SetNextItemWidth(230);
  if (ImGui::InputInt("##WordCount", &g_state.passphraseWordCount)) {
    changed = true;
  }
  g_state.passphraseWordCount = std::clamp(g_state.passphraseWordCount,
                                           AppConfig::PASSPHRASE_MIN_WORDS,
                                           AppConfig::PASSPHRASE_MAX_WORDS);

  ImGui::SameLine();
  ImGui::TextUnformatted("Numbers:");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(230);
  if (ImGui::InputInt("##NumberCount", &g_state.passphraseNumberCount)) {
    changed = true;
  }
  ImGui::SameLine();
  if (ImGui::Button("Max Entropy")) {
    g_state.passphraseNumberCount =
        CSPRNG::FewestPassphraseNumbersForMostBits(g_state.passphraseWordCount);
    changed = true;
  }
  g_state.passphraseNumberCount =
      std::clamp(g_state.passphraseNumberCount, 0,
                 g_state.passphraseWordCount *
                     AppConfig::PASSPHRASE_MAX_NUMBERS_PER_WORD);
  HelpMarker("Random digits (0-9) added at the start or end of random words,\n"
             "at most one before and one after each word, so up to twice\n"
             "the word count. Example: 4word-word7-2word.\n"
             "Max Entropy sets the number count that gives the most bits for\n"
             "the word count; when two counts tie, it picks the lower one.");

  BeginOptionRow("Separator:");
  ImGui::SetNextItemWidth(150);
  ImGui::InputText("##Separator", g_state.passphraseSeparator.data(),
                   g_state.passphraseSeparator.size());

  BeginOptionRow("Case:");
  for (int letterCase = 0; letterCase < PASSPHRASE_CASE_COUNT; letterCase++) {
    if (letterCase > 0)
      ImGui::SameLine();
    if (ImGui::RadioButton(CSPRNG::PassphraseCaseName(letterCase),
                           g_state.passphraseCase == letterCase)) {
      g_state.passphraseCase = letterCase;
      changed = true;
    }
  }
  HelpMarker("Every word list is lowercase, so each case gives the same\n"
             "number of passphrases and the same bits.");

  RenderPassphraseStrength();
  RenderSeparatorWarning();
  RenderNumberWarning();

  return changed;
}
