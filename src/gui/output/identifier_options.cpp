#include "format_options.h"
#include "../../core/app_state.h"
#include "../../logic/formats/identifier_formats.h"
#include "../widgets.h"
#include "imgui.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>

static const char NANOID_ALPHABET_HELP[] =
    "Each character is drawn from the alphabet with the same rejection\n"
    "sampling as Raw Data's Base 10, 36, 58 and 62: a random byte that\n"
    "would favor some characters is skipped, so every character is\n"
    "equally likely.\n"
    "\n"
    "No look-alikes leaves out 0 1 2 5 I O S Z l o s u v, which are easy\n"
    "to mix up. A custom alphabet takes 2 to 94 printable ASCII\n"
    "characters, each one once.";

static const char MAC_ADDRESS_HELP[] =
    "The second hex digit is always 2, 6, A or E. In the first byte,\n"
    "one bit marks the address as locally administered (set by software,\n"
    "not burned in by a manufacturer) and another is cleared so it is\n"
    "unicast. The other 46 bits are random, so the address never clashes\n"
    "with a manufacturer's address. Use it for virtual machines,\n"
    "containers, test networks or a randomized Wi-Fi address.";

static constexpr double COLLISION_CHANCE = 0.01;
static constexpr double LARGEST_EXACT_COUNT_LOG2 = 60.0;
static constexpr int NANOID_DEFAULT_LENGTH = 21;
static const uint8_t EXAMPLE_MAC_BYTES[CSPRNG::MAC_ADDRESS_BYTE_COUNT] = {0x02, 0x5E, 0x10,
                                                                          0x3A, 0xC4, 0x7F};

static float WidestText(const char *(*nameOf)(int), int count) {
  float widest = 0.0f;
  for (int i = 0; i < count; i++)
    widest = std::max(widest, ImGui::CalcTextSize(nameOf(i)).x);
  return widest;
}

static bool NamedCombo(const char *id, int &value, const char *(*nameOf)(int), int count) {
  bool changed = false;
  ImGui::SetNextItemWidth(ComboWidthForText(WidestText(nameOf, count)));
  if (ImGui::BeginCombo(id, nameOf(value))) {
    for (int i = 0; i < count; i++) {
      const bool selected = (i == value);
      if (ImGui::Selectable(nameOf(i), selected) && !selected) {
        value = i;
        changed = true;
      }
      if (selected)
        ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }
  return changed;
}

static void StartCustomAlphabetFrom(const std::string &characters) {
  std::vector<char> &buffer = g_state.nanoIdCustomAlphabet;
  if (buffer.empty() || buffer[0] != '\0')
    return;
  const size_t length = std::min(characters.size(), buffer.size() - 1);
  std::copy(characters.begin(), characters.begin() + length, buffer.begin());
}

static std::string IdCountText(double countLog2) {
  if (countLog2 < 1.0)
    return "under 2";
  if (countLog2 > LARGEST_EXACT_COUNT_LOG2)
    return "2^" + std::to_string(static_cast<int>(countLog2));
  return WithThousandsSeparators(static_cast<uint64_t>(std::pow(2.0, countLog2)));
}

static void RenderNanoIdStats(const std::string &alphabet, int length) {
  BeginOptionRow("Per ID:", false);
  const std::string error = CSPRNG::NanoIdAlphabetError(alphabet);
  if (!error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
    ImGui::TextWrapped("%s", error.c_str());
    ImGui::PopStyleColor();
    return;
  }
  const double bits = CSPRNG::NanoIdBits(alphabet.size(), length);
  char bitsText[32];
  snprintf(bitsText, sizeof(bitsText), "%.1f", bits);
  HighlightedStat(bitsText, "random bits");
  InlineDivider();
  HighlightedStat(IdCountText(CSPRNG::IdsBeforeCollisionChanceLog2(bits, COLLISION_CHANCE)),
                  "IDs before a 1% chance that any two match");
}

bool RenderNanoIdOptions() {
  bool changed = false;
  BeginOptionRow("Alphabet:");
  const std::string previousAlphabet = CSPRNG::NanoIdAlphabetOf(g_state);
  if (NamedCombo("##NanoIdAlphabet", g_state.nanoIdAlphabet, CSPRNG::NanoIdAlphabetName,
                 NANOID_ALPHABET_COUNT)) {
    if (g_state.nanoIdAlphabet == NANOID_ALPHABET_CUSTOM)
      StartCustomAlphabetFrom(previousAlphabet);
    changed = true;
  }
  HelpMarker(NANOID_ALPHABET_HELP);

  BeginOptionRow("Characters:");
  if (g_state.nanoIdAlphabet == NANOID_ALPHABET_CUSTOM) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputText("##NanoIdCustomAlphabet", g_state.nanoIdCustomAlphabet.data(),
                         g_state.nanoIdCustomAlphabet.size(),
                         ImGuiInputTextFlags_CharsNoBlank))
      changed = true;
  } else {
    const std::string alphabet = CSPRNG::NanoIdAlphabetOf(g_state);
    ImGui::TextColored(UiColor::LabelText, "%s", alphabet.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("(%d)", static_cast<int>(alphabet.size()));
  }

  BeginOptionRow("Length:");
  ImGui::SetNextItemWidth(230);
  if (ImGui::InputInt("##NanoIdLength", &g_state.nanoIdLength))
    changed = true;
  g_state.nanoIdLength = std::clamp(g_state.nanoIdLength, AppConfig::NANOID_MIN_LENGTH,
                                    AppConfig::NANOID_MAX_LENGTH);
  ImGui::SameLine();
  ImGui::TextDisabled("(NanoID's default is %d)", NANOID_DEFAULT_LENGTH);

  RenderNanoIdStats(CSPRNG::NanoIdAlphabetOf(g_state), CSPRNG::NanoIdLengthOf(g_state));
  return changed;
}

static bool RenderUlidOrderingRow() {
  BeginOptionRow("Batch ordering:");
  bool changed = NamedCombo("##UlidOrdering", g_state.ulidOrdering, CSPRNG::UlidOrderingName,
                            ULID_ORDERING_COUNT);
  if (g_state.ulidOrdering != ULID_MONOTONIC_RANDOM)
    return changed;

  ImGui::SameLine(0.0f, 24.0f);
  ImGui::AlignTextToFramePadding();
  ImGui::Text("Increment:");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(130);
  if (ImGui::InputInt("random bits##UlidIncrement", &g_state.ulidIncrementBits))
    changed = true;
  g_state.ulidIncrementBits = std::clamp(g_state.ulidIncrementBits,
                                         AppConfig::ULID_MIN_INCREMENT_BITS,
                                         AppConfig::ULID_MAX_INCREMENT_BITS);
  char helpText[128];
  snprintf(helpText, sizeof(helpText),
           "Each ULID adds a random amount from 1 to 2^bits (%d-%d).",
           AppConfig::ULID_MIN_INCREMENT_BITS, AppConfig::ULID_MAX_INCREMENT_BITS);
  HelpMarker(helpText);
  return changed;
}

static void RenderPerUlidStats() {
  const int firstUlidBits = CSPRNG::ULID_RANDOM_BITS - 1;
  BeginOptionRow("Per ULID:", false);
  switch (g_state.ulidOrdering) {
  case ULID_MONOTONIC_RANDOM:
    HighlightedStat(std::to_string(g_state.ulidIncrementBits),
                    "random bits per step (79 for the first ULID of each millisecond)");
    InlineDivider();
    HighlightedStat(PowerOfTwoText(firstUlidBits - g_state.ulidIncrementBits) + "+",
                    "ULIDs per millisecond before the timestamp moves forward");
    break;
  case ULID_MONOTONIC_PLUS_ONE:
    HighlightedStat("0", "random bits per step (79 for the first ULID of each millisecond)");
    InlineDivider();
    HighlightedStat(PowerOfTwoText(firstUlidBits) + "+",
                    "ULIDs per millisecond before the timestamp moves forward");
    break;
  default:
    HighlightedStat(std::to_string(CSPRNG::ULID_RANDOM_BITS), "random bits");
    InlineDivider();
    HighlightedStat("No", "ordering within a millisecond");
    break;
  }
}

static void RenderUlidWarnings() {
  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(1);
  ImGui::PushStyleColor(ImGuiCol_Text, UiColor::Warning);
  if (g_state.ulidOrdering == ULID_MONOTONIC_PLUS_ONE)
    ImGui::TextWrapped(
        "Easy to guess: within one millisecond, each ULID is the one before "
        "it plus 1, so anyone who sees one can work out the next. Use "
        "Monotonic random unless that does not matter.");
  if (g_state.ulidOrdering == ULID_MONOTONIC_RANDOM &&
      g_state.ulidIncrementBits <= AppConfig::ULID_WARN_INCREMENT_BITS)
    ImGui::TextWrapped(
        "Easy to guess: with %d-bit increments, anyone who sees one ULID can "
        "find the next one from the same millisecond in at most %s tries. "
        "Use more than %d bits unless that does not matter.",
        g_state.ulidIncrementBits, PowerOfTwoText(g_state.ulidIncrementBits).c_str(),
        AppConfig::ULID_WARN_INCREMENT_BITS);
  ImGui::PopStyleColor();
  ImGui::TextColored(UiColor::Warning,
                     "Note: each ULID reveals its creation time (to the millisecond).");
}

static void RenderUlidExplanation() {
  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(1);
  if (!ImGui::CollapsingHeader("How it works##ulid"))
    return;
  ImGui::TextWrapped(
      "A ULID is the current time in milliseconds (48 bits) followed by 80 "
      "random bits, written as 26 Crockford Base 32 characters. Like UUID "
      "v7, sorting ULIDs as text puts them in the order they were made. "
      "Batch ordering decides how the 80 bits are filled when many ULIDs "
      "are made in the same millisecond:");
  ImGui::Spacing();
  ImGui::Bullet();
  ImGui::TextWrapped(
      "Monotonic random. The 80 bits start from a random value each "
      "millisecond, with the top bit clear to leave room, and each ULID "
      "adds a random amount. The batch stays in order and the next ULID "
      "cannot be guessed.");
  ImGui::Bullet();
  ImGui::TextWrapped(
      "Monotonic +1 (ULID spec). Each ULID adds 1, as the ULID spec "
      "describes. The batch stays in order, but the next ULID is easy to "
      "guess.");
  ImGui::Bullet();
  ImGui::TextWrapped(
      "None: Fully random. All 80 bits are random for every ULID. ULIDs "
      "made in the same millisecond can come out in any order.");
  ImGui::Spacing();
  ImGui::TextWrapped(
      "If the 80 bits run out within one millisecond, the timestamp is moved "
      "forward by 1 ms so a batch always stays in order, the same as UUID v7 "
      "(the ULID spec stops with an error instead).");
  ImGui::Spacing();
  ImGui::SeparatorText("Further info");
  ImGui::TextLinkOpenURL("ULID specification", "https://github.com/ulid/spec");
}

bool RenderUlidOptions() {
  BeginOptionRow("Style:");
  ImGui::Checkbox("Lowercase", &g_state.ulidLowercase);
  ImGui::SameLine();
  ImGui::TextDisabled("(26 characters: 48-bit time, then 80 random bits)");

  const bool changed = RenderUlidOrderingRow();
  RenderPerUlidStats();
  RenderUlidWarnings();
  RenderUlidExplanation();
  return changed;
}

static std::string ExampleMacAddress() {
  const std::vector<uint8_t> exampleBytes(std::begin(EXAMPLE_MAC_BYTES),
                                          std::end(EXAMPLE_MAC_BYTES));
  std::vector<uint8_t> binaryValue;
  const std::vector<char> text = CSPRNG::GenerateMacAddress(
      exampleBytes, g_state.macSeparator, g_state.macUppercase, binaryValue);
  return std::string(text.begin(), text.end());
}

bool RenderMacAddressOptions() {
  BeginOptionRow("Style:");
  NamedCombo("##MacSeparator", g_state.macSeparator, CSPRNG::MacSeparatorName,
             MAC_SEPARATOR_COUNT);
  ImGui::SameLine();
  ImGui::Checkbox("Uppercase", &g_state.macUppercase);
  ImGui::SameLine();
  ImGui::TextDisabled("(%s)", ExampleMacAddress().c_str());

  BeginOptionRow("Address:", false);
  ImGui::TextColored(UiColor::LabelText, "Locally administered unicast,");
  ImGui::SameLine(0.0f, 4.0f);
  HighlightedStat(std::to_string(CSPRNG::MAC_ADDRESS_RANDOM_BITS), "random bits");
  HelpMarker(MAC_ADDRESS_HELP);
  return false;
}
