#include "test_framework.h"
#include "test_data.h"
#include "../src/core/app_state.h"
#include "../src/logic/formats/identifier_formats.h"
#include "../src/logic/formats/raw_data_format.h"
#include "../src/logic/output_export.h"
#include "../src/logic/output_generator.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

using CSPRNG::GenerationResult;
using CSPRNG::UlidOptions;
using CSPRNG::UlidState;
using CSPRNG::UniformDraws;
using Tests::MICROPHONE_ONLY;
using Tests::TextOf;

namespace {

constexpr uint64_t SAMPLE_TIMESTAMP_MS = 1700000000000ULL;
constexpr uint64_t LARGEST_ULID_TIMESTAMP_MS = (1ULL << 48) - 1;
constexpr int DEFAULT_NANOID_LENGTH = 21;
constexpr size_t MAC_TEXT_LENGTH = 17;

std::string AlphabetOf(int alphabet) {
    OutputSettings settings;
    settings.nanoIdAlphabet = alphabet;
    return CSPRNG::NanoIdAlphabetOf(settings);
}

std::string AllPrintableAscii() {
    std::string characters;
    for (char c = '!'; c <= '~'; c++)
        characters.push_back(c);
    return characters;
}

void SetCustomAlphabet(OutputSettings& settings, const char* characters) {
    std::fill(settings.nanoIdCustomAlphabet.begin(), settings.nanoIdCustomAlphabet.end(), '\0');
    std::copy(characters, characters + strlen(characters), settings.nanoIdCustomAlphabet.begin());
}

std::string NanoIdText(const std::vector<uint8_t>& bytes, const std::string& alphabet, int length,
                       std::vector<uint8_t>& binaryValue) {
    UniformDraws draws(bytes);
    return TextOf(CSPRNG::GenerateNanoId(draws, alphabet, length, binaryValue));
}

UlidOptions OptionsWithOrdering(int ordering, bool lowercase = false) {
    UlidOptions options;
    options.ordering = ordering;
    options.lowercase = lowercase;
    return options;
}

std::string UlidText(const std::vector<uint8_t>& bytes, const UlidOptions& options,
                     uint64_t nowMs, UlidState& state, std::vector<uint8_t>& binaryValue) {
    return TextOf(CSPRNG::GenerateUlid(bytes, options, nowMs, state, binaryValue));
}

std::vector<uint8_t> DecodedUlid(const std::string& text) {
    const char* alphabet = CSPRNG::CrockfordBase32Alphabet();
    std::vector<uint8_t> bytes(CSPRNG::ULID_BYTE_COUNT, 0);
    const int leadingPadBits = static_cast<int>(CSPRNG::ULID_TEXT_LENGTH) * 5 -
                               static_cast<int>(CSPRNG::ULID_BYTE_COUNT) * 8;
    for (size_t c = 0; c < text.size(); c++) {
        const char* found = strchr(alphabet, toupper(static_cast<unsigned char>(text[c])));
        const unsigned value = found ? static_cast<unsigned>(found - alphabet) : 0;
        for (int b = 0; b < 5; b++) {
            const int bit = static_cast<int>(c) * 5 + b - leadingPadBits;
            if (bit >= 0 && ((value >> (4 - b)) & 1u))
                bytes[bit / 8] |= static_cast<uint8_t>(0x80u >> (bit % 8));
        }
    }
    return bytes;
}

uint64_t TimestampOf(const std::vector<uint8_t>& ulidBytes) {
    uint64_t timestamp = 0;
    for (size_t i = 0; i < 6 && i < ulidBytes.size(); i++)
        timestamp = (timestamp << 8) | ulidBytes[i];
    return timestamp;
}

std::string MacText(const std::vector<uint8_t>& bytes, int separator, bool uppercase,
                    std::vector<uint8_t>& binaryValue) {
    return TextOf(CSPRNG::GenerateMacAddress(bytes, separator, uppercase, binaryValue));
}

void FeedFullMicrophoneStartup() {
    g_state.entropyPool.SecureWipe();
    g_state.entropyPool.AddDataPoints(
        Tests::SamplePoints(Entropy::EntropySource::Microphone, Tests::FIRST_FULL_CREDIT_SEED, 0,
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

}

TEST(NanoIdUsesTheSameDigitDrawAsRawData) {
    const uint64_t BITS = 128;
    const CSPRNG::RawDataLayout layout = CSPRNG::GetRawDataLayout(CSPRNG::RAW_BASE62, BITS);
    std::vector<uint8_t> bytes = {0xFF, 0x00, 0xF8, 0x3D, 0x3E, 0xF7};
    const std::vector<uint8_t> rest = Tests::RandomBytes(
        310, static_cast<size_t>(layout.randomByteCount) - bytes.size());
    bytes.insert(bytes.end(), rest.begin(), rest.end());

    std::vector<uint8_t> rawBinary;
    const std::string raw = TextOf(CSPRNG::GenerateRawData(
        bytes, static_cast<int>(BITS), RAW_DATA_UNIT_BITS, CSPRNG::RAW_BASE62, 0, false, rawBinary));
    std::vector<uint8_t> nanoIdBinary;
    const std::string nanoId =
        NanoIdText(bytes, AlphabetOf(NANOID_ALPHABET_ALPHANUMERIC),
                   static_cast<int>(layout.characterCount), nanoIdBinary);

    CHECK_EQ(nanoId.substr(0, 4), std::string("0z0z"));
    CHECK_EQ(nanoId, raw);
    CHECK(nanoIdBinary == rawBinary);
}

TEST(NanoIdAlphabetsAndTheirErrors) {
    CHECK_EQ(AlphabetOf(NANOID_ALPHABET_URL_SAFE).size(), size_t(64));
    CHECK_EQ(AlphabetOf(NANOID_ALPHABET_ALPHANUMERIC).size(), size_t(62));
    CHECK_EQ(AlphabetOf(NANOID_ALPHABET_LOWERCASE).size(), size_t(36));
    CHECK_EQ(AlphabetOf(NANOID_ALPHABET_NO_LOOKALIKES).size(), size_t(49));
    CHECK_EQ(AlphabetOf(NANOID_ALPHABET_HEX), std::string("0123456789abcdef"));
    CHECK_EQ(AlphabetOf(NANOID_ALPHABET_NUMBERS), std::string("0123456789"));
    CHECK_EQ(AlphabetOf(-1), AlphabetOf(NANOID_ALPHABET_URL_SAFE));
    for (int alphabet = 0; alphabet < NANOID_ALPHABET_CUSTOM; alphabet++)
        CHECK(CSPRNG::NanoIdAlphabetError(AlphabetOf(alphabet)).empty());
    for (char lookalike : std::string("0125IOSZlosuv"))
        CHECK(AlphabetOf(NANOID_ALPHABET_NO_LOOKALIKES).find(lookalike) == std::string::npos);

    CHECK(CSPRNG::NanoIdAlphabetError("ab").empty());
    CHECK(CSPRNG::NanoIdAlphabetError(AllPrintableAscii()).empty());
    CHECK_EQ(AllPrintableAscii().size(), size_t(94));
    CHECK_EQ(CSPRNG::NanoIdAlphabetError(""),
             std::string("The alphabet needs at least 2 different characters."));
    CHECK_EQ(CSPRNG::NanoIdAlphabetError("a"),
             std::string("The alphabet needs at least 2 different characters."));
    CHECK(CSPRNG::NanoIdAlphabetError("abca").find("\"a\" more than once") != std::string::npos);
    CHECK_EQ(CSPRNG::NanoIdAlphabetError("ab c"),
             std::string("The alphabet can only use printable ASCII characters, without spaces."));
    CHECK(!CSPRNG::NanoIdAlphabetError("ab\xC3\xA9").empty());

    OutputSettings settings;
    settings.outputFormat = FORMAT_NANOID;
    settings.nanoIdAlphabet = NANOID_ALPHABET_CUSTOM;
    CHECK_EQ(CSPRNG::NanoIdAlphabetOf(settings), std::string());
    CHECK(!CSPRNG::NanoIdError(settings).empty());
    SetCustomAlphabet(settings, "xyz");
    CHECK_EQ(CSPRNG::NanoIdAlphabetOf(settings), std::string("xyz"));
    CHECK(CSPRNG::NanoIdError(settings).empty());
    SetCustomAlphabet(settings, "xyzx");
    CHECK(!CSPRNG::NanoIdError(settings).empty());
    settings.outputFormat = FORMAT_ULID;
    CHECK(CSPRNG::NanoIdError(settings).empty());

    settings.nanoIdLength = 0;
    CHECK_EQ(CSPRNG::NanoIdLengthOf(settings), AppConfig::NANOID_MIN_LENGTH);
    settings.nanoIdLength = AppConfig::NANOID_MAX_LENGTH + 1;
    CHECK_EQ(CSPRNG::NanoIdLengthOf(settings), AppConfig::NANOID_MAX_LENGTH);
}

TEST(NanoIdBitsBudgetsAndCollisionCounts) {
    CHECK_EQ(CSPRNG::NanoIdByteBudget(64, DEFAULT_NANOID_LENGTH), size_t(21));
    CHECK_EQ(CSPRNG::NanoIdByteBudget(16, 32), size_t(32));
    CHECK_EQ(CSPRNG::NanoIdByteBudget(62, DEFAULT_NANOID_LENGTH), size_t(27));
    CHECK_EQ(CSPRNG::NanoIdByteBudget(49, DEFAULT_NANOID_LENGTH), size_t(28));
    CHECK_EQ(CSPRNG::NanoIdByteBudget(65, DEFAULT_NANOID_LENGTH), size_t(46));
    CHECK_EQ(CSPRNG::NanoIdByteBudget(94, DEFAULT_NANOID_LENGTH), size_t(48));
    CHECK_EQ(CSPRNG::NanoIdByteBudget(65, AppConfig::NANOID_MAX_LENGTH), size_t(5624));
    CHECK_EQ(CSPRNG::NanoIdByteBudget(1, DEFAULT_NANOID_LENGTH), size_t(0));

    CHECK(std::fabs(CSPRNG::NanoIdBits(64, DEFAULT_NANOID_LENGTH) - 126.0) < 1e-9);
    CHECK(std::fabs(CSPRNG::NanoIdBits(10, 3) - 3 * std::log2(10.0)) < 1e-9);
    CHECK(std::fabs(CSPRNG::IdsBeforeCollisionChanceLog2(126.0, 0.01) - 60.1817) < 1e-3);
}

TEST(NanoIdTopsUpRandomBytesMidId) {
    const std::vector<uint8_t> rejectedOnly(4, 0xFF);
    size_t topUps = 0;
    UniformDraws draws(rejectedOnly, [&topUps](size_t byteCount) {
        topUps++;
        std::vector<uint8_t> more(byteCount, 0);
        for (size_t i = 0; i < more.size(); i++)
            more[i] = static_cast<uint8_t>(i + 1);
        return more;
    });
    std::vector<uint8_t> binaryValue;
    const std::string id = TextOf(CSPRNG::GenerateNanoId(
        draws, AlphabetOf(NANOID_ALPHABET_ALPHANUMERIC), 3, binaryValue));
    CHECK_EQ(id, std::string("123"));
    CHECK_EQ(topUps, size_t(1));
    CHECK(binaryValue == (std::vector<uint8_t>{1, 2, 3}));

    std::vector<uint8_t> unused;
    CHECK_THROWS(NanoIdText(rejectedOnly, AlphabetOf(NANOID_ALPHABET_ALPHANUMERIC), 1, unused));
    CHECK_THROWS(NanoIdText(Tests::RandomBytes(311, 64), "aa", 1, unused));
}

TEST(UlidMatchesKnownValues) {
    std::vector<uint8_t> binaryValue;
    UlidState state;
    CHECK_EQ(UlidText(std::vector<uint8_t>(16, 0), OptionsWithOrdering(ULID_FULLY_RANDOM), 0, state,
                      binaryValue),
             std::string(26, '0'));

    state = UlidState{};
    CHECK_EQ(UlidText(std::vector<uint8_t>(16, 0xFF), OptionsWithOrdering(ULID_FULLY_RANDOM),
                      LARGEST_ULID_TIMESTAMP_MS, state, binaryValue),
             std::string("7") + std::string(25, 'Z'));
    CHECK(binaryValue == std::vector<uint8_t>(16, 0xFF));

    std::vector<uint8_t> sequence;
    for (uint8_t b = 6; b < 16; b++)
        sequence.push_back(b);
    sequence.resize(16, 0);
    state = UlidState{};
    CHECK_EQ(UlidText(sequence, OptionsWithOrdering(ULID_FULLY_RANDOM), 0x000102030405ULL, state,
                      binaryValue),
             std::string("00041061050R3GG28A1C60T3GF"));
    std::vector<uint8_t> expected;
    for (uint8_t b = 0; b < 16; b++)
        expected.push_back(b);
    CHECK(binaryValue == expected);

    state = UlidState{};
    CHECK_EQ(UlidText(sequence, OptionsWithOrdering(ULID_FULLY_RANDOM, true), 0x000102030405ULL, state,
                      binaryValue),
             std::string("00041061050r3gg28a1c60t3gf"));

    state = UlidState{};
    CHECK_EQ(UlidText(sequence, OptionsWithOrdering(ULID_FULLY_RANDOM), 1469918176385ULL, state,
                      binaryValue)
                 .substr(0, 10),
             std::string("01ARYZ6S41"));

    CHECK(UlidText(std::vector<uint8_t>(15, 0), OptionsWithOrdering(ULID_FULLY_RANDOM), 0, state,
                   binaryValue)
              .empty());
}

TEST(UlidTextAndBinaryMatch) {
    size_t mismatches = 0;
    for (int ordering = 0; ordering < ULID_ORDERING_COUNT; ordering++) {
        UlidState state;
        for (uint64_t i = 0; i < 300; i++) {
            std::vector<uint8_t> binaryValue;
            const std::string ulid =
                UlidText(Tests::RandomBytes(320 + i, 16), OptionsWithOrdering(ordering),
                         SAMPLE_TIMESTAMP_MS + i / 50, state, binaryValue);
            if (ulid.size() != CSPRNG::ULID_TEXT_LENGTH || ulid[0] > '7' ||
                DecodedUlid(ulid) != binaryValue || TimestampOf(binaryValue) < SAMPLE_TIMESTAMP_MS)
                mismatches++;
        }
    }
    CHECK_EQ(mismatches, size_t(0));
}

TEST(UlidBatchesStayOrdered) {
    for (int ordering : {ULID_MONOTONIC_RANDOM, ULID_MONOTONIC_PLUS_ONE}) {
        for (int incrementBits : {AppConfig::ULID_MIN_INCREMENT_BITS, 32,
                                  AppConfig::ULID_MAX_INCREMENT_BITS}) {
            UlidOptions options = OptionsWithOrdering(ordering);
            options.incrementBits = incrementBits;
            UlidState state;
            std::string previous;
            size_t outOfOrder = 0;
            size_t timestampMoved = 0;
            for (uint64_t i = 0; i < 500; i++) {
                std::vector<uint8_t> binaryValue;
                const uint64_t clockGoesBack = (i % 100 == 99) ? 5 : 0;
                const std::string ulid =
                    UlidText(Tests::RandomBytes(400 + i, 16), options,
                             SAMPLE_TIMESTAMP_MS - clockGoesBack, state, binaryValue);
                if (ulid.size() != CSPRNG::ULID_TEXT_LENGTH || ulid <= previous)
                    outOfOrder++;
                if (TimestampOf(binaryValue) != SAMPLE_TIMESTAMP_MS)
                    timestampMoved++;
                previous = ulid;
            }
            CHECK_EQ(outOfOrder, size_t(0));
            CHECK_EQ(timestampMoved, size_t(0));
        }
    }

    UlidState state;
    std::vector<uint8_t> first;
    std::vector<uint8_t> second;
    UlidText(Tests::RandomBytes(500, 16), OptionsWithOrdering(ULID_MONOTONIC_PLUS_ONE),
             SAMPLE_TIMESTAMP_MS, state, first);
    UlidText(Tests::RandomBytes(501, 16), OptionsWithOrdering(ULID_MONOTONIC_PLUS_ONE),
             SAMPLE_TIMESTAMP_MS, state, second);
    CHECK(first.size() == 16 && second.size() == 16);
    if (first.size() == 16 && second.size() == 16) {
        CHECK((first[6] & 0x80) == 0);
        CHECK(std::equal(first.begin(), first.begin() + 15, second.begin()) ||
              first[15] == 0xFF);
        CHECK_EQ(static_cast<uint8_t>(first[15] + 1), second[15]);
    }
}

TEST(UlidOverflowMovesTheTimestampForward) {
    UlidState state;
    state.hasLastTimestamp = true;
    state.lastTimestampMs = SAMPLE_TIMESTAMP_MS;
    state.randomHigh = 0xFFFF;
    state.randomLow = UINT64_MAX;
    std::vector<uint8_t> binaryValue;
    const std::string ulid = UlidText(std::vector<uint8_t>(16, 0xFF),
                                      OptionsWithOrdering(ULID_MONOTONIC_PLUS_ONE),
                                      SAMPLE_TIMESTAMP_MS, state, binaryValue);
    CHECK_EQ(ulid.size(), CSPRNG::ULID_TEXT_LENGTH);
    CHECK_EQ(TimestampOf(binaryValue), SAMPLE_TIMESTAMP_MS + 1);
    CHECK_EQ(binaryValue[6], uint8_t(0x7F));
    CHECK_EQ(binaryValue[15], uint8_t(0xFF));

    CHECK_EQ(CSPRNG::UlidBits(ULID_FULLY_RANDOM), 80.0);
    CHECK_EQ(CSPRNG::UlidBits(ULID_MONOTONIC_RANDOM), 79.0);
    CHECK_EQ(CSPRNG::UlidBits(ULID_MONOTONIC_PLUS_ONE), 79.0);
}

TEST(MacAddressesAreLocallyAdministeredUnicast) {
    std::vector<uint8_t> binaryValue;
    CHECK_EQ(MacText(std::vector<uint8_t>(6, 0xFF), MAC_SEPARATOR_COLON, true, binaryValue),
             std::string("FE:FF:FF:FF:FF:FF"));
    CHECK(binaryValue == (std::vector<uint8_t>{0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}));
    CHECK_EQ(MacText(std::vector<uint8_t>(6, 0x00), MAC_SEPARATOR_HYPHEN, false, binaryValue),
             std::string("02-00-00-00-00-00"));

    const std::vector<uint8_t> sample = {0xA9, 0xBC, 0xDE, 0xF0, 0x12, 0x34};
    CHECK_EQ(MacText(sample, MAC_SEPARATOR_DOT, false, binaryValue),
             std::string("aabc.def0.1234"));
    CHECK_EQ(MacText(sample, MAC_SEPARATOR_NONE, true, binaryValue),
             std::string("AABCDEF01234"));
    CHECK_EQ(MacText(sample, 99, true, binaryValue), std::string("AA:BC:DE:F0:12:34"));
    CHECK(MacText(std::vector<uint8_t>(5, 0), MAC_SEPARATOR_COLON, true, binaryValue).empty());

    size_t wrongSecondDigit = 0;
    for (uint64_t i = 0; i < 1000; i++) {
        const std::string mac =
            MacText(Tests::RandomBytes(600 + i, 6), MAC_SEPARATOR_COLON, true, binaryValue);
        if (mac.size() != MAC_TEXT_LENGTH || std::string("26AE").find(mac[1]) == std::string::npos)
            wrongSecondDigit++;
    }
    CHECK_EQ(wrongSecondDigit, size_t(0));
}

TEST(IdentifiersGenerateEndToEnd) {
    FeedFullMicrophoneStartup();
    OutputSettings nanoIds;
    nanoIds.outputFormat = FORMAT_NANOID;
    nanoIds.nanoIdAlphabet = NANOID_ALPHABET_NO_LOOKALIKES;
    nanoIds.outputQuantity = 5;
    const GenerationResult ids = CSPRNG::GenerateOutput(MICROPHONE_ONLY, nanoIds);
    CHECK(ids.success);
    const std::string alphabet = AlphabetOf(NANOID_ALPHABET_NO_LOOKALIKES);
    const std::vector<std::string> idLines = Lines(OutputText(ids));
    CHECK_EQ(idLines.size(), size_t(5));
    for (const std::string& id : idLines) {
        CHECK_EQ(id.size(), static_cast<size_t>(DEFAULT_NANOID_LENGTH));
        CHECK(id.find_first_not_of(alphabet) == std::string::npos);
    }
    CHECK_EQ(ids.binaryOutput.size(), size_t(5 * DEFAULT_NANOID_LENGTH));

    nanoIds.nanoIdAlphabet = NANOID_ALPHABET_CUSTOM;
    SetCustomAlphabet(nanoIds, "abcb");
    const GenerationResult badAlphabet = CSPRNG::GenerateOutput(MICROPHONE_ONLY, nanoIds);
    CHECK(!badAlphabet.success);
    CHECK_EQ(badAlphabet.errorMessage, CSPRNG::NanoIdAlphabetError("abcb"));
    CHECK(badAlphabet.output.empty());

    OutputSettings ulids;
    ulids.outputFormat = FORMAT_ULID;
    ulids.outputQuantity = 200;
    const GenerationResult ulidResult = CSPRNG::GenerateOutput(MICROPHONE_ONLY, ulids);
    CHECK(ulidResult.success);
    const std::vector<std::string> ulidLines = Lines(OutputText(ulidResult));
    CHECK_EQ(ulidLines.size(), size_t(200));
    size_t outOfOrder = 0;
    for (size_t i = 0; i < ulidLines.size(); i++) {
        if (ulidLines[i].size() != CSPRNG::ULID_TEXT_LENGTH ||
            (i > 0 && ulidLines[i] <= ulidLines[i - 1]))
            outOfOrder++;
    }
    CHECK_EQ(outOfOrder, size_t(0));
    CHECK_EQ(ulidResult.binaryOutput.size(), size_t(200 * 16));

    OutputSettings macs;
    macs.outputFormat = FORMAT_MAC_ADDRESS;
    macs.outputQuantity = 3;
    macs.numberListItems = true;
    const GenerationResult macResult = CSPRNG::GenerateOutput(MICROPHONE_ONLY, macs);
    CHECK(macResult.success);
    const std::vector<std::string> macLines = Lines(OutputText(macResult));
    CHECK_EQ(macLines.size(), size_t(3));
    for (size_t i = 0; i < macLines.size(); i++) {
        CHECK_EQ(macLines[i].size(), MAC_TEXT_LENGTH + 3);
        CHECK_EQ(macLines[i].substr(0, 3), std::to_string(i + 1) + ". ");
    }
    CHECK_EQ(macResult.binaryOutput.size(), size_t(18));
}

TEST(IdentifierSettingsAreExported) {
    const auto exportedSettings = []() {
        std::string exported;
        for (const OutputSetting& setting : CaptureOutputSettings())
            exported += setting.name + "=" + setting.value + ";";
        return exported;
    };
    const OutputSettings defaults;
    g_state.outputQuantity = 1;

    g_state.outputFormat = FORMAT_NANOID;
    g_state.nanoIdAlphabet = NANOID_ALPHABET_HEX;
    g_state.nanoIdLength = 32;
    CHECK_EQ(exportedSettings(), std::string("quantity=1;alphabet=Hexadecimal: 0-9 a-f;"
                                             "characters=0123456789abcdef;length=32;"));

    g_state.outputFormat = FORMAT_ULID;
    CHECK_EQ(exportedSettings(),
             std::string("quantity=1;lowercase=false;ordering=Monotonic random;incrementBits=32;"));
    g_state.ulidOrdering = ULID_MONOTONIC_PLUS_ONE;
    CHECK_EQ(exportedSettings(),
             std::string("quantity=1;lowercase=false;ordering=Monotonic +1 (ULID spec);"));

    g_state.outputFormat = FORMAT_MAC_ADDRESS;
    g_state.macSeparator = MAC_SEPARATOR_DOT;
    CHECK_EQ(exportedSettings(),
             std::string("quantity=1;separator=Dots (Cisco);uppercase=false;"));

    g_state.outputFormat = FORMAT_DECIMAL;
    g_state.nanoIdAlphabet = defaults.nanoIdAlphabet;
    g_state.nanoIdLength = defaults.nanoIdLength;
    g_state.ulidOrdering = defaults.ulidOrdering;
    g_state.macSeparator = defaults.macSeparator;
}
