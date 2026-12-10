#include "output_export.h"
#include "formats/card_formats.h"
#include "formats/character_minimums.h"
#include "formats/dice_formats.h"
#include "formats/identifier_formats.h"
#include "formats/key_formats.h"
#include "formats/list_formats.h"
#include "formats/raw_data_format.h"
#include "formats/text_formats.h"
#include "list_input.h"
#include "word_lists.h"
#include <cstdint>
#include <cstring>

static constexpr char CSV_LINE_END[] = "\r\n";
static constexpr char CSV_FORMULA_ESCAPE[] = "'";
static constexpr char HEX_DIGITS[] = "0123456789ABCDEF";

class ExportWriter {
public:
  ExportWriter() = default;
  explicit ExportWriter(std::vector<char> &output) : m_output(&output) {}

  void Append(const char *data, size_t length) {
    m_size += length;
    if (!m_output)
      return;
    Crypto::ReserveWithoutLeavingCopies(*m_output, length);
    m_output->insert(m_output->end(), data, data + length);
  }

  void Append(const char *text) { Append(text, strlen(text)); }

  void Append(const std::string &text) { Append(text.data(), text.size()); }

  size_t Size() const { return m_size; }

private:
  std::vector<char> *m_output = nullptr;
  size_t m_size = 0;
};

template <typename WriteExport>
static std::vector<char> BuildExactlySized(WriteExport writeExport) {
  ExportWriter sizeCounter;
  writeExport(sizeCounter);

  std::vector<char> output;
  try {
    output.reserve(sizeCounter.Size());
    ExportWriter writer(output);
    writeExport(writer);
  } catch (...) {
    Crypto::SecureClearVector(output);
    throw;
  }
  return output;
}

static OutputSetting NumberSetting(const char *name, long long value) {
  return {name, std::to_string(value), false};
}

static OutputSetting BooleanSetting(const char *name, bool value) {
  return {name, value ? "true" : "false", false};
}

static OutputSetting TextSetting(const char *name, const std::string &value) {
  return {name, value, true};
}

static const char *UuidV7OrderingName(int ordering) {
  switch (ordering) {
  case UUIDV7_DEDICATED_COUNTER:
    return "Method 1: Dedicated counter";
  case UUIDV7_MONOTONIC_RANDOM:
    return "Method 2: Monotonic random";
  default:
    return "None: Fully random";
  }
}

static const char *OneTimePadInputName(int inputMode) {
  switch (inputMode) {
  case ONE_TIME_PAD_TEXT_INPUT:
    return "Text Input";
  case ONE_TIME_PAD_MESSAGE_LENGTH_INPUT:
    return "Message Length";
  default:
    return "File Input";
  }
}

static void AddCharacterMinimumSettings(std::vector<OutputSetting> &settings) {
  static const char *const MINIMUM_SETTING_NAMES[CHARACTER_CATEGORY_COUNT] = {
      "minimumNumbers", "minimumUppercase", "minimumLowercase", "minimumSpecial"};
  const CSPRNG::CharacterRules rules = CSPRNG::CharacterRulesOf(g_state);
  if (!CSPRNG::HasCharacterMinimums(rules))
    return;
  for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
    if (rules.included[category])
      settings.push_back(NumberSetting(MINIMUM_SETTING_NAMES[category],
                                       CSPRNG::EffectiveMinimum(rules, category)));
  }
}

static void AddRandomCharactersSettings(std::vector<OutputSetting> &settings) {
  const CSPRNG::CharacterRules rules = CSPRNG::CharacterRulesOf(g_state);
  settings.push_back(NumberSetting("length", rules.length));
  if (rules.useCustomSet) {
    settings.push_back(TextSetting("customSet", rules.customSet));
  } else {
    settings.push_back(BooleanSetting("numbers", g_state.includeNumbers));
    settings.push_back(BooleanSetting("uppercase", g_state.includeUppercase));
    settings.push_back(BooleanSetting("lowercase", g_state.includeLowercase));
    settings.push_back(BooleanSetting("special", g_state.includeSpecial));
  }
  settings.push_back(BooleanSetting("excludeLookAlikes", rules.excludeLookAlikes));
  if (!rules.excluded.empty())
    settings.push_back(TextSetting("excluded", rules.excluded));
  if (CSPRNG::CharacterPoolIsCustomized(rules))
    settings.push_back(TextSetting("characters", CSPRNG::CharacterPool(rules)));
  AddCharacterMinimumSettings(settings);
}

static void AddRawDataSettings(std::vector<OutputSetting> &settings) {
  settings.push_back(NumberSetting("amount", g_state.rawDataAmount));
  settings.push_back(TextSetting(
      "unit", g_state.rawDataUnit == RAW_DATA_UNIT_BITS ? "bits" : "bytes"));

  const int encoding = g_state.rawDataEncoding;
  if (encoding < 0 || encoding >= CSPRNG::RAW_ENCODING_COUNT)
    return;
  const bool grouped = g_state.rawDataGroupingEnabled[encoding];
  settings.push_back(BooleanSetting("grouping", grouped));
  if (grouped)
    settings.push_back(
        NumberSetting("groupSize", g_state.rawDataGroupSize[encoding]));
  if (CSPRNG::RawEncodingHasSingleCaseLetters(encoding))
    settings.push_back(
        BooleanSetting("uppercase", g_state.rawDataUppercase[encoding]));
}

static void AddUuidSettings(std::vector<OutputSetting> &settings) {
  settings.push_back(BooleanSetting("uppercase", g_state.uuidUppercase));
  settings.push_back(BooleanSetting("hyphens", g_state.uuidHyphens));
  if (g_state.outputFormat != FORMAT_UUID_V7)
    return;

  settings.push_back(
      TextSetting("ordering", UuidV7OrderingName(g_state.uuidV7Ordering)));
  if (g_state.uuidV7Ordering == UUIDV7_DEDICATED_COUNTER)
    settings.push_back(NumberSetting("counterBits", g_state.uuidV7CounterBits));
  else if (g_state.uuidV7Ordering == UUIDV7_MONOTONIC_RANDOM)
    settings.push_back(
        NumberSetting("incrementBits", g_state.uuidV7IncrementBits));
}

static void AddNanoIdSettings(std::vector<OutputSetting> &settings) {
  settings.push_back(
      TextSetting("alphabet", CSPRNG::NanoIdAlphabetName(g_state.nanoIdAlphabet)));
  settings.push_back(TextSetting("characters", CSPRNG::NanoIdAlphabetOf(g_state)));
  settings.push_back(NumberSetting("length", CSPRNG::NanoIdLengthOf(g_state)));
}

static void AddUlidSettings(std::vector<OutputSetting> &settings) {
  const CSPRNG::UlidOptions options = CSPRNG::UlidOptionsOf(g_state);
  settings.push_back(BooleanSetting("lowercase", options.lowercase));
  settings.push_back(TextSetting("ordering", CSPRNG::UlidOrderingName(options.ordering)));
  if (options.ordering == ULID_MONOTONIC_RANDOM)
    settings.push_back(NumberSetting("incrementBits", options.incrementBits));
}

static void AddMacAddressSettings(std::vector<OutputSetting> &settings) {
  settings.push_back(
      TextSetting("separator", CSPRNG::MacSeparatorName(g_state.macSeparator)));
  settings.push_back(BooleanSetting("uppercase", g_state.macUppercase));
}

static void AddKeySettings(std::vector<OutputSetting> &settings) {
  const int encoding = CSPRNG::SelectedKeyEncoding(g_state);
  settings.push_back(
      TextSetting("algorithm", CSPRNG::SelectedKeyAlgorithm(g_state).name));
  settings.push_back(NumberSetting("bytes", CSPRNG::KeyByteCount(g_state)));
  settings.push_back(TextSetting("encoding", CSPRNG::KeyEncodingName(encoding)));
  if (encoding == KEY_ENCODING_HEX)
    settings.push_back(BooleanSetting("uppercase", g_state.keyHexUppercase));
}

static void AddDiceSettings(std::vector<OutputSetting> &settings) {
  settings.push_back(TextSetting("notation", std::string(CSPRNG::DiceNotationOf(g_state))));
  settings.push_back(BooleanSetting("showDice", g_state.diceShowRolls));
}

static void AddCoinSettings(std::vector<OutputSetting> &settings) {
  settings.push_back(NumberSetting("flips", CSPRNG::CoinFlipCount(g_state)));
  settings.push_back(TextSetting("style", CSPRNG::CoinStyleName(g_state.coinStyle)));
  settings.push_back(BooleanSetting("tally", g_state.coinShowTally));
}

static void AddCardSettings(std::vector<OutputSetting> &settings) {
  const CSPRNG::CardDeal deal = CSPRNG::CardDealOf(g_state);
  settings.push_back(TextSetting("deck", CSPRNG::CardDeckName(deal.deck)));
  settings.push_back(NumberSetting("decks", deal.deckCount));
  settings.push_back(NumberSetting("hands", deal.hands));
  settings.push_back(NumberSetting("cardsPerHand", deal.cardsPerHand));
  settings.push_back(BooleanSetting("suitSymbols", deal.suitSymbols));
  settings.push_back(BooleanSetting("sortedHands", deal.sortHands));
}

static void AddOneTimePadSettings(std::vector<OutputSetting> &settings) {
  settings.push_back(
      TextSetting("input", OneTimePadInputName(g_state.oneTimePadInputMode)));
  switch (g_state.oneTimePadInputMode) {
  case ONE_TIME_PAD_TEXT_INPUT:
    settings.push_back(NumberSetting(
        "length",
        static_cast<long long>(strlen(g_state.oneTimePadMessage.data()))));
    break;
  case ONE_TIME_PAD_MESSAGE_LENGTH_INPUT:
    settings.push_back(NumberSetting("length", g_state.oneTimePadMessageLength));
    break;
  default: {
    const std::string path = g_state.oneTimePadFilePath.data();
    settings.push_back(
        TextSetting("file", path.substr(path.find_last_of("\\/") + 1)));
    settings.push_back(NumberSetting("bytes", g_state.oneTimePadFileSize));
    break;
  }
  }
}

static void AddListSettings(std::vector<OutputSetting> &settings) {
  const CSPRNG::ListFormat format = CSPRNG::ListFormatOf(g_state);
  settings.push_back(NumberSetting(
      "items", static_cast<long long>(CSPRNG::CountListItems(CSPRNG::ListTextOf(g_state), format))));
  settings.push_back(BooleanSetting("oneItemPerLine", format.oneItemPerLine));
  if (!format.oneItemPerLine)
    settings.push_back(TextSetting("separator", std::string(format.separator)));
  settings.push_back(BooleanSetting("trimSpaces", format.trimSpaces));
  if (g_state.outputFormat != FORMAT_LIST_PICK)
    return;
  settings.push_back(BooleanSetting("allowRepeats", CSPRNG::ListPicksCanRepeat(g_state)));
  settings.push_back(BooleanSetting("removePicked", g_state.listRemovePicked));
  settings.push_back(BooleanSetting("weights", g_state.listUseWeights));
}

std::vector<OutputSetting> CaptureOutputSettings() {
  std::vector<OutputSetting> settings;
  if (g_state.outputFormat != FORMAT_ONE_TIME_PAD &&
      g_state.outputFormat != FORMAT_LIST_SHUFFLE)
    settings.push_back(NumberSetting("quantity", g_state.outputQuantity));

  switch (g_state.outputFormat) {
  case FORMAT_DECIMAL:
    settings.push_back(NumberSetting("digits", g_state.decimalDigits));
    break;
  case FORMAT_INTEGER:
    settings.push_back(NumberSetting("min", g_state.integerMin));
    settings.push_back(NumberSetting("max", g_state.integerMax));
    break;
  case FORMAT_RANDOM_CHARACTERS:
    AddRandomCharactersSettings(settings);
    break;
  case FORMAT_RAW_DATA:
    AddRawDataSettings(settings);
    break;
  case FORMAT_PASSPHRASE:
    settings.push_back(TextSetting(
        "wordList", WordLists::Get(g_state.passphraseWordList).name));
    settings.push_back(NumberSetting("words", g_state.passphraseWordCount));
    settings.push_back(NumberSetting("numbers", g_state.passphraseNumberCount));
    settings.push_back(
        TextSetting("separator", g_state.passphraseSeparator.data()));
    settings.push_back(TextSetting(
        "capitalization", CSPRNG::PassphraseCaseName(g_state.passphraseCase)));
    break;
  case FORMAT_UUID_V4:
  case FORMAT_UUID_V7:
    AddUuidSettings(settings);
    break;
  case FORMAT_NANOID:
    AddNanoIdSettings(settings);
    break;
  case FORMAT_ULID:
    AddUlidSettings(settings);
    break;
  case FORMAT_MAC_ADDRESS:
    AddMacAddressSettings(settings);
    break;
  case FORMAT_ONE_TIME_PAD:
    AddOneTimePadSettings(settings);
    break;
  case FORMAT_LIST_PICK:
  case FORMAT_LIST_SHUFFLE:
    AddListSettings(settings);
    break;
  case FORMAT_SECRET_KEY:
  case FORMAT_NONCE:
  case FORMAT_PRIVATE_KEY:
    AddKeySettings(settings);
    break;
  case FORMAT_DICE:
    AddDiceSettings(settings);
    break;
  case FORMAT_COIN_FLIP:
    AddCoinSettings(settings);
    break;
  case FORMAT_DEAL_CARDS:
    AddCardSettings(settings);
    break;
  }
  return settings;
}

template <typename ItemVisitor>
static void ForEachJoinedItem(const char *text, size_t length,
                              const GeneratedOutputDetails &details,
                              ItemVisitor visitItem) {
  size_t itemStart = 0;
  for (size_t i = 0; i < details.joinedItemLengths.size(); i++) {
    const size_t itemLength = details.joinedItemLengths[i];
    if (itemStart > length || itemLength > length - itemStart)
      return;
    visitItem(i, text + itemStart, itemLength);
    itemStart += itemLength + details.joinedSeparatorLength;
  }
}

template <typename ItemVisitor>
static void ForEachItem(const char *text, size_t length,
                        const GeneratedOutputDetails &details,
                        ItemVisitor visitItem) {
  if (!details.joinedItemLengths.empty()) {
    ForEachJoinedItem(text, length, details, visitItem);
    return;
  }
  const bool numberedItems = details.numberedItems;
  size_t itemIndex = 0;
  size_t lineStart = 0;
  while (lineStart < length) {
    const char *lineEnd = static_cast<const char *>(
        memchr(text + lineStart, '\n', length - lineStart));
    const size_t lineLength =
        lineEnd ? static_cast<size_t>(lineEnd - (text + lineStart))
                : length - lineStart;
    const bool isBlankLineBetweenItems = lineLength == 0;

    if (!isBlankLineBetweenItems) {
      const char *item = text + lineStart;
      size_t itemLength = lineLength;
      if (numberedItems) {
        const std::string numberPrefix = std::to_string(itemIndex + 1) + ". ";
        if (itemLength >= numberPrefix.size() &&
            memcmp(item, numberPrefix.data(), numberPrefix.size()) == 0) {
          item += numberPrefix.size();
          itemLength -= numberPrefix.size();
        }
      }
      visitItem(itemIndex, item, itemLength);
      itemIndex++;
    }
    lineStart += lineLength + 1;
  }
}

static void AppendQuotedHex(ExportWriter &out, const char *data,
                            size_t length) {
  out.Append("\"");
  for (size_t i = 0; i < length; i++) {
    const uint8_t byte = static_cast<uint8_t>(data[i]);
    const char hexPair[] = {HEX_DIGITS[byte >> 4], HEX_DIGITS[byte & 0x0F]};
    out.Append(hexPair, sizeof(hexPair));
  }
  out.Append("\"");
}

static void AppendCsvField(ExportWriter &csv, const char *field,
                           size_t length, const char *prefix = "") {
  csv.Append("\"");
  csv.Append(prefix);
  size_t runStart = 0;
  for (size_t i = 0; i < length; i++) {
    if (field[i] != '"')
      continue;
    csv.Append(field + runStart, i - runStart);
    csv.Append("\"\"");
    runStart = i + 1;
  }
  csv.Append(field + runStart, length - runStart);
  csv.Append("\"");
}

static void AppendCsvField(ExportWriter &csv, const std::string &field) {
  AppendCsvField(csv, field.data(), field.size());
}

static void AppendCsvTextCell(ExportWriter &csv, const char *field,
                             size_t length) {
  const bool spreadsheetWouldRunIt =
      CSPRNG::StartsLikeSpreadsheetFormula(field, length);
  AppendCsvField(csv, field, length,
                 spreadsheetWouldRunIt ? CSV_FORMULA_ESCAPE : "");
}

static void AppendCsvKeyOrCiphertext(ExportWriter &csv, const char *data,
                                     size_t length, bool fileMode) {
  if (fileMode)
    AppendQuotedHex(csv, data, length);
  else
    AppendCsvField(csv, data, length);
}

static void WriteOneTimePadCsv(ExportWriter &csv, const char *key,
                               const char *ciphertext, size_t length,
                               bool fileMode) {
  AppendCsvField(csv, "key");
  if (ciphertext) {
    csv.Append(",");
    AppendCsvField(csv, "ciphertext");
  }
  csv.Append(CSV_LINE_END);

  AppendCsvKeyOrCiphertext(csv, key, length, fileMode);
  if (ciphertext) {
    csv.Append(",");
    AppendCsvKeyOrCiphertext(csv, ciphertext, length, fileMode);
  }
  csv.Append(CSV_LINE_END);
}

static void WriteItemsCsv(ExportWriter &csv,
                          const GeneratedOutputDetails &details,
                          const char *text, size_t length) {
  if (details.numberedItems) {
    AppendCsvField(csv, "#");
    csv.Append(",");
  }
  AppendCsvField(csv, details.type);
  csv.Append(CSV_LINE_END);

  const bool itemsAreSignedNumbers = details.format == FORMAT_INTEGER;
  ForEachItem(text, length, details,
              [&csv, &details, itemsAreSignedNumbers](size_t index, const char *item,
                                                      size_t itemLength) {
                if (details.numberedItems) {
                  AppendCsvField(csv, std::to_string(index + 1));
                  csv.Append(",");
                }
                if (itemsAreSignedNumbers)
                  AppendCsvField(csv, item, itemLength);
                else
                  AppendCsvTextCell(csv, item, itemLength);
                csv.Append(CSV_LINE_END);
              });
}

std::vector<char> BuildOneTimePadCsv(const char *key, const char *ciphertext,
                                     size_t length, bool fileMode) {
  return BuildExactlySized([&](ExportWriter &csv) {
    WriteOneTimePadCsv(csv, key, ciphertext, length, fileMode);
  });
}

std::vector<char> BuildOutputCsv(const GeneratedOutputDetails &details,
                                 const char *text, size_t length) {
  if (details.format == FORMAT_ONE_TIME_PAD)
    return BuildOneTimePadCsv(text, nullptr, length, false);

  return BuildExactlySized([&](ExportWriter &csv) {
    WriteItemsCsv(csv, details, text, length);
  });
}

static void AppendJsonString(ExportWriter &json, const char *text,
                             size_t length) {
  json.Append("\"");
  size_t runStart = 0;
  for (size_t i = 0; i < length; i++) {
    const unsigned char character = static_cast<unsigned char>(text[i]);
    const bool isControlCharacter = character < 0x20;
    if (!isControlCharacter && character != '"' && character != '\\')
      continue;

    json.Append(text + runStart, i - runStart);
    if (isControlCharacter) {
      const char unicodeEscape[] = {'\\', 'u', '0', '0',
                                    HEX_DIGITS[character >> 4],
                                    HEX_DIGITS[character & 0x0F]};
      json.Append(unicodeEscape, sizeof(unicodeEscape));
    } else {
      const char backslashEscape[] = {'\\', text[i]};
      json.Append(backslashEscape, sizeof(backslashEscape));
    }
    runStart = i + 1;
  }
  json.Append(text + runStart, length - runStart);
  json.Append("\"");
}

static void AppendJsonString(ExportWriter &json, const std::string &text) {
  AppendJsonString(json, text.data(), text.size());
}

static void AppendJsonMemberName(ExportWriter &json, const char *name) {
  json.Append("  ");
  AppendJsonString(json, name);
  json.Append(": ");
}

static void AppendJsonTextMember(ExportWriter &json, const char *name,
                                 const std::string &value) {
  AppendJsonMemberName(json, name);
  AppendJsonString(json, value);
  json.Append(",\n");
}

static void AppendJsonSettings(ExportWriter &json,
                               const std::vector<OutputSetting> &settings) {
  AppendJsonMemberName(json, "settings");
  json.Append("{");
  for (size_t i = 0; i < settings.size(); i++) {
    json.Append(i == 0 ? "\n    " : ",\n    ");
    AppendJsonString(json, settings[i].name);
    json.Append(": ");
    if (settings[i].isText)
      AppendJsonString(json, settings[i].value);
    else
      json.Append(settings[i].value);
  }
  json.Append(settings.empty() ? "},\n" : "\n  },\n");
}

static void AppendJsonHeader(ExportWriter &json,
                             const GeneratedOutputDetails &details,
                             const std::string &generatedAt) {
  json.Append("{\n");
  AppendJsonTextMember(json, "app", "TRNG");
  AppendJsonTextMember(json, "version", APP_VERSION);
  AppendJsonTextMember(json, "category", details.category);
  AppendJsonTextMember(json, "type", details.type);
  AppendJsonSettings(json, details.settings);
  AppendJsonTextMember(json, "securityMode", details.securityMode);
  AppendJsonTextMember(json, "generatedAt", generatedAt);
}

static void AppendJsonKeyOrCiphertext(ExportWriter &json, const char *data,
                                      size_t length, bool fileMode) {
  if (fileMode)
    AppendQuotedHex(json, data, length);
  else
    AppendJsonString(json, data, length);
}

static void WriteOneTimePadJson(ExportWriter &json,
                                const GeneratedOutputDetails &details,
                                const std::string &generatedAt,
                                const char *key, const char *ciphertext,
                                size_t length, bool fileMode) {
  AppendJsonHeader(json, details, generatedAt);
  AppendJsonTextMember(json, "encoding", fileMode ? "hex" : "text");

  AppendJsonMemberName(json, "key");
  AppendJsonKeyOrCiphertext(json, key, length, fileMode);
  if (ciphertext) {
    json.Append(",\n");
    AppendJsonMemberName(json, "ciphertext");
    AppendJsonKeyOrCiphertext(json, ciphertext, length, fileMode);
  }
  json.Append("\n}\n");
}

static void WriteItemsJson(ExportWriter &json,
                           const GeneratedOutputDetails &details,
                           const std::string &generatedAt, const char *text,
                           size_t length) {
  AppendJsonHeader(json, details, generatedAt);
  AppendJsonMemberName(json, "items");
  json.Append("[");
  ForEachItem(text, length, details,
              [&json](size_t index, const char *item, size_t itemLength) {
                json.Append(index == 0 ? "\n    " : ",\n    ");
                AppendJsonString(json, item, itemLength);
              });
  json.Append("\n  ]\n}\n");
}

std::vector<char> BuildOneTimePadJson(const GeneratedOutputDetails &details,
                                      const std::string &generatedAt,
                                      const char *key, const char *ciphertext,
                                      size_t length, bool fileMode) {
  return BuildExactlySized([&](ExportWriter &json) {
    WriteOneTimePadJson(json, details, generatedAt, key, ciphertext, length,
                        fileMode);
  });
}

std::vector<char> BuildOutputJson(const GeneratedOutputDetails &details,
                                  const std::string &generatedAt,
                                  const char *text, size_t length) {
  if (details.format == FORMAT_ONE_TIME_PAD)
    return BuildOneTimePadJson(details, generatedAt, text, nullptr, length,
                               false);

  return BuildExactlySized([&](ExportWriter &json) {
    WriteItemsJson(json, details, generatedAt, text, length);
  });
}
