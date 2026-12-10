#include "test_framework.h"
#include "test_data.h"
#include "../config/AppConfig.h"
#include "../src/core/output_format.h"
#include "../src/crypto/secure_mem.h"
#include "../src/crypto/sha512.h"
#include "../src/logic/formats/number_formats.h"
#include "../src/logic/formats/one_time_pad_format.h"
#include "../src/logic/formats/raw_data_format.h"
#include "../src/logic/formats/text_formats.h"
#include "../src/logic/formats/uuid_formats.h"
#include "../src/logic/word_lists.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstring>
#include <stdexcept>

using Tests::BytesOf;
using Tests::TextOf;

namespace {

struct EncodingVector {
    int encoding;
    const char* input;
    const char* expected;
};

const EncodingVector WHOLE_BYTE_ENCODING_VECTORS[] = {
    {CSPRNG::RAW_BASE64, "foobar", "Zm9vYmFy"},
    {CSPRNG::RAW_BASE64, "fooba", "Zm9vYmE="},
    {CSPRNG::RAW_BASE64, "f", "Zg=="},
    {CSPRNG::RAW_BASE64URL, "fooba", "Zm9vYmE"},
    {CSPRNG::RAW_BASE32, "foobar", "MZXW6YTBOI======"},
    {CSPRNG::RAW_BASE32, "fo", "MZXQ===="},
    {CSPRNG::RAW_BASE45, "AB", "BB8"},
    {CSPRNG::RAW_BASE45, "Hello!!", "%69 VD92EX0"},
    {CSPRNG::RAW_BASE45, "base-45", "UJCLQE7W581"},
    {CSPRNG::RAW_BASE85, "foobar", "W^Zp|VR8"},
    {CSPRNG::RAW_BASE85, "hello world!", "Xk~0{Zy<MXa%^NF"},
    {CSPRNG::RAW_OCTAL, "foobar", "3146755730460562"},
};

constexpr bool UPPERCASE = true;
constexpr bool LOWERCASE = false;
constexpr int NO_GROUPING = 0;

std::string EncodeBytes(int encoding, const std::vector<uint8_t>& bytes, int amountInBytes,
                        bool uppercase = UPPERCASE, int groupSize = NO_GROUPING) {
    std::vector<uint8_t> binaryValue;
    return TextOf(CSPRNG::GenerateRawData(bytes, amountInBytes, RAW_DATA_UNIT_BYTES, encoding,
                                          groupSize, uppercase, binaryValue));
}

int OneTimePadIndex(char character) {
    const char* found = strchr(CSPRNG::ONE_TIME_PAD_ALPHABET, character);
    return found && character != '\0' ? static_cast<int>(found - CSPRNG::ONE_TIME_PAD_ALPHABET)
                                      : -1;
}

uint64_t UuidTimestampMs(const std::string& uuid) {
    const std::string timestampHex = uuid.substr(0, 8) + uuid.substr(9, 4);
    return std::stoull(timestampHex, nullptr, 16);
}

uint64_t NowMs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::system_clock::now().time_since_epoch())
                                     .count());
}

}

TEST(DecimalRejectsDrawsAboveTheLastWholeRange) {
    std::vector<uint8_t> binaryValue;
    const std::vector<uint8_t> bytes = {0xFF, 0xFF, 0xFF, 0xFA, 0x00, 0x07};
    CHECK_EQ(TextOf(CSPRNG::GenerateDecimal(bytes, 1, binaryValue)), std::string("0.7"));
    CHECK(binaryValue == std::vector<uint8_t>{7});
    CHECK_THROWS(CSPRNG::GenerateDecimal(std::vector<uint8_t>(64, 0xFF), 1, binaryValue));
}

TEST(IntegerRejectsDrawsBelowTheBias) {
    std::vector<uint8_t> binaryValue;
    bool allDrawsRejected = true;
    const std::vector<uint8_t> bytes = {0, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 13};
    CHECK_EQ(TextOf(CSPRNG::GenerateInteger(bytes, 0, 9, allDrawsRejected, binaryValue)),
             std::string("3"));
    CHECK(!allDrawsRejected);
    CHECK(binaryValue == (std::vector<uint8_t>{3, 0, 0, 0, 0, 0, 0, 0}));
    CHECK_EQ(TextOf(CSPRNG::GenerateInteger(bytes, 9, 0, allDrawsRejected, binaryValue)),
             std::string("3"));

    const std::vector<uint8_t> zeroDraw(8, 0);
    CHECK_EQ(TextOf(CSPRNG::GenerateInteger(zeroDraw, LLONG_MIN, LLONG_MAX, allDrawsRejected,
                                            binaryValue)),
             std::string("-9223372036854775808"));

    CHECK(CSPRNG::GenerateInteger(std::vector<uint8_t>(7, 0), 0, 9, allDrawsRejected,
                                  binaryValue)
              .empty());
    CHECK(allDrawsRejected);
}

TEST(RandomCharactersRejectBiasedDraws) {
    std::vector<uint8_t> binaryValue;
    const std::vector<uint8_t> bytes = {0xFF, 0xFA, 0x00, 0x03};
    CHECK_EQ(TextOf(CSPRNG::GenerateRandomCharacters(bytes, 1, "0123456789", binaryValue)),
             std::string("3"));
    CHECK(binaryValue == std::vector<uint8_t>{3});
    CHECK_THROWS(CSPRNG::GenerateRandomCharacters(std::vector<uint8_t>(64, 0xFF), 1,
                                                  "0123456789", binaryValue));
    CHECK(CSPRNG::GenerateRandomCharacters(bytes, 1, "", binaryValue).empty());
    CHECK_EQ(TextOf(CSPRNG::GenerateRandomCharacters({0x00, 0x02}, 1, "xyz", binaryValue)),
             std::string("z"));
}

TEST(RandomCharactersFailingMidPasswordLeavesNoCharacterIndices) {
    std::vector<uint8_t> binaryValue = {9, 9};
    const std::vector<uint8_t> bytesForThreeCharacters = {0x00, 0x01, 0x00, 0x02, 0x00, 0x03};
    CHECK_THROWS(CSPRNG::GenerateRandomCharacters(bytesForThreeCharacters, 5, "0123456789",
                                                  binaryValue));
    CHECK(binaryValue.empty());
}

TEST(WipedOnScopeExitClearsTheVectorWhenAnExceptionLeavesTheScope) {
    std::vector<char> secret = {'s', 'e', 'c', 'r', 'e', 't'};
    try {
        const Crypto::WipedOnScopeExit secretWiper(secret);
        throw std::runtime_error("leaving the scope");
    } catch (const std::runtime_error &) {
    }
    CHECK(secret.empty());
}

TEST(PassphraseRejectsBiasedDraws) {
    const std::vector<std::string> words = {"alpha", "bravo", "charlie"};
    const std::vector<uint8_t> bytes = {0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x02, 0x00, 0x00, 0x04};
    std::vector<uint8_t> binaryValue;
    CHECK_EQ(TextOf(CSPRNG::GeneratePassphrase(bytes, 2, 0, "-", PASSPHRASE_LOWERCASE, words,
                                               binaryValue)),
             std::string("charlie-bravo"));
    CHECK(binaryValue == (std::vector<uint8_t>{2, 0, 0, 0, 1, 0, 0, 0}));
    CHECK_THROWS(CSPRNG::GeneratePassphrase(bytes, 2, 5, "-", PASSPHRASE_LOWERCASE, words,
                                            binaryValue));
    CHECK(std::fabs(CSPRNG::PassphraseNumberBits(1, 1) - (std::log2(10.0) + 1.0)) < 1e-9);
}

TEST(PassphraseMostBitsNumberCount) {
    CHECK_EQ(CSPRNG::FewestPassphraseNumbersForMostBits(1), 2);
    CHECK_EQ(CSPRNG::FewestPassphraseNumbersForMostBits(5), 9);
    CHECK_EQ(CSPRNG::FewestPassphraseNumbersForMostBits(16), 29);
    CHECK_EQ(CSPRNG::FewestPassphraseNumbersForMostBits(27), 49);
    CHECK_EQ(CSPRNG::FewestPassphraseNumbersForMostBits(0), 0);
    const long long DIGITS = 10;
    const auto checkBestIsLowestPeak = [&](int wordCount) {
        const int best = CSPRNG::FewestPassphraseNumbersForMostBits(wordCount);
        const long long slots =
            static_cast<long long>(wordCount) * AppConfig::PASSPHRASE_MAX_NUMBERS_PER_WORD;
        CHECK(best >= 0 && best <= slots);
        if (best > 0)
            CHECK(DIGITS * (slots - best + 1) > best);
        if (best < slots)
            CHECK(DIGITS * (slots - best) <= best + 1);
        if ((slots + 1) % (DIGITS + 1) == 0)
            CHECK(DIGITS * (slots - best) == best + 1);
    };
    const int BRUTE_FORCE_MAX_WORDS = 300;
    for (int wordCount = 1; wordCount <= BRUTE_FORCE_MAX_WORDS; wordCount++) {
        checkBestIsLowestPeak(wordCount);
        const int best = CSPRNG::FewestPassphraseNumbersForMostBits(wordCount);
        const double bestBits = CSPRNG::PassphraseNumberBits(wordCount, best);
        const int slots = wordCount * AppConfig::PASSPHRASE_MAX_NUMBERS_PER_WORD;
        for (int numbers = 0; numbers <= slots; numbers++)
            CHECK(CSPRNG::PassphraseNumberBits(wordCount, numbers) <= bestBits + 1e-6);
    }
    checkBestIsLowestPeak(AppConfig::PASSPHRASE_MAX_WORDS);
}

TEST(PassphraseNumbersGoIntoFreeSlots) {
    const std::vector<std::string> words = {"alpha", "bravo", "charlie"};
    const std::vector<uint8_t> bytes = Tests::RandomBytes(21, 256);
    std::vector<uint8_t> binaryValue;
    const std::string passphrase =
        TextOf(CSPRNG::GeneratePassphrase(bytes, 3, 4, " ", PASSPHRASE_LOWERCASE, words,
                                          binaryValue));
    const auto digits = std::count_if(passphrase.begin(), passphrase.end(),
                                      [](char character) { return character >= '0' && character <= '9'; });
    CHECK_EQ(digits, 4);
}

TEST(PassphraseCaseStyles) {
    const std::vector<std::string> words = {"alpha", "bravo", "charlie"};
    const std::vector<uint8_t> bytes = {0x00, 0x00, 0x02, 0x00, 0x00, 0x00};
    std::vector<uint8_t> lowerBinary;
    std::vector<uint8_t> binaryValue;
    CHECK_EQ(TextOf(CSPRNG::GeneratePassphrase(bytes, 2, 0, "-", PASSPHRASE_LOWERCASE, words,
                                               lowerBinary)),
             std::string("charlie-alpha"));
    CHECK_EQ(TextOf(CSPRNG::GeneratePassphrase(bytes, 2, 0, "-", PASSPHRASE_TITLE_CASE, words,
                                               binaryValue)),
             std::string("Charlie-Alpha"));
    CHECK(binaryValue == lowerBinary);
    CHECK_EQ(TextOf(CSPRNG::GeneratePassphrase(bytes, 2, 0, "-", PASSPHRASE_UPPERCASE, words,
                                               binaryValue)),
             std::string("CHARLIE-ALPHA"));
    CHECK(binaryValue == lowerBinary);

    const std::vector<std::string> mixedWords = {"McDonald", "x-ray"};
    const std::vector<uint8_t> numberBytes = {0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
                                              0x00, 0x00, 0x00, 0x00, 0x00, 0x07};
    CHECK_EQ(TextOf(CSPRNG::GeneratePassphrase(numberBytes, 2, 1, " ", PASSPHRASE_TITLE_CASE,
                                               mixedWords, binaryValue)),
             std::string("7Mcdonald X-ray"));
    CHECK_EQ(TextOf(CSPRNG::GeneratePassphrase(numberBytes, 2, 1, " ", PASSPHRASE_LOWERCASE,
                                               mixedWords, binaryValue)),
             std::string("7mcdonald x-ray"));
    CHECK_EQ(std::string(CSPRNG::PassphraseCaseName(PASSPHRASE_TITLE_CASE)),
             std::string("Title Case"));
}

TEST(WordListsAreLowercaseSoEveryCaseKeepsTheirBits) {
    for (int wordListId = 0; wordListId < WORD_LIST_COUNT; wordListId++) {
        const WordLists::WordList& list = WordLists::Get(wordListId);
        CHECK(list.IsUsable());
        for (unsigned char character = 'A'; character <= 'Z'; character++)
            CHECK(!list.usesCharacter[character]);
    }
}

TEST(WordListsLoadFromTheExe) {
    const size_t expectedWordCounts[WORD_LIST_COUNT] = {123565, 7776, 2048,
                                                         65536, 17576, 117435};
    for (int wordListId = 0; wordListId < WORD_LIST_COUNT; wordListId++) {
        const WordLists::WordList& list = WordLists::Get(wordListId);
        CHECK(list.IsUsable());
        CHECK_EQ(list.words.size(), expectedWordCounts[wordListId]);
        CHECK(std::fabs(list.bitsPerWord -
                        std::log2(static_cast<double>(expectedWordCounts[wordListId]))) < 1e-9);
    }
    CHECK(WordLists::Get(WORD_LIST_EFF_LARGE).noWordStartsAnother);
    CHECK_EQ(WordLists::Get(WORD_LIST_CARDWARE).words.front(), std::string("abandon"));
    CHECK_EQ(WordLists::Get(WORD_LIST_CARDWARE).words.back(), std::string("zoom"));
}

TEST(WordListContentsMatchTheirSha512) {
    const char* const expectedHashes[WORD_LIST_COUNT] = {
        "ea883fa45d68deec0dce05c6e0684bbf35b19bc93d65b48e9ee6e06c096caadc"
        "b3f241c2172d59acb1635f4285d244005538326478c5cc7a1c0ac7fc69212bdf",
        "0e3ce97356f7af72e2432f7cb49deb849e545754758f16e2d708e5f31f027314"
        "9105d6ab7fae2bb6bb7d82ae645278681bc159fbad925df87084e273a699a3f6",
        "416c71ba30018ea292bb36cdc23c9329673485a8d8933266a9d9a7cc72153b8b"
        "aed3d430f52eab4f5d3addf6583611b3777a50454599f1e42716f5f879621123",
        "7083bd84feb51d524c8c0f01570b1cc4fc0d4c2c374255a3b1e7352230c9fdb3"
        "84a8d5d281d7457d6d1edc10fc0cfb00454022e06404d41308f47f501bb40624",
        "604a2563e295575fefb3efe2344f9894fe06e97a646a712a29991d0555e01c85"
        "2618ebd3416bebd935c130af9f87f45fb616779e3c05e93e36ce361653108a29",
        "c3e34fda88caa6762f741a22d80018b7b5fefe16172c757f49ba4a46e1d045c0"
        "e1d724514be2270deff80b5f856b2bc504ab3c7f730d6bff1f2bc58e048957e4",
    };
    const uint8_t wordEnd = '\n';
    for (int wordListId = 0; wordListId < WORD_LIST_COUNT; wordListId++) {
        Crypto::SHA512::Hasher hasher;
        for (const std::string& word : WordLists::Get(wordListId).words) {
            hasher.Update(reinterpret_cast<const uint8_t*>(word.data()), word.size());
            hasher.Update(&wordEnd, 1);
        }
        const Crypto::SHA512::Hash hash = hasher.Finish();
        CHECK_EQ(Tests::BytesToHex(hash.data(), hash.size()),
                 std::string(expectedHashes[wordListId]));
    }
}

TEST(RawDataWholeByteEncodings) {
    for (const EncodingVector& vector : WHOLE_BYTE_ENCODING_VECTORS) {
        const std::vector<uint8_t> input = BytesOf(vector.input);
        CHECK_EQ(EncodeBytes(vector.encoding, input, static_cast<int>(input.size())),
                 std::string(vector.expected));
    }
}

TEST(RawDataHexCaseGroupingAndBinaryValue) {
    const std::vector<uint8_t> input = BytesOf("foobar");
    CHECK_EQ(EncodeBytes(CSPRNG::RAW_HEX, input, 6, LOWERCASE), std::string("666f6f626172"));
    CHECK_EQ(EncodeBytes(CSPRNG::RAW_HEX, input, 6, UPPERCASE, 4),
             std::string("666F 6F62 6172"));

    std::vector<uint8_t> binaryValue;
    CSPRNG::GenerateRawData(input, 6, RAW_DATA_UNIT_BYTES, CSPRNG::RAW_HEX, NO_GROUPING,
                            UPPERCASE, binaryValue);
    CHECK(binaryValue == input);
    CHECK_THROWS(CSPRNG::GenerateRawData(input, 7, RAW_DATA_UNIT_BYTES, CSPRNG::RAW_HEX,
                                         NO_GROUPING, UPPERCASE, binaryValue));
}

TEST(RawDataBitStreamEncodings) {
    std::vector<uint8_t> binaryValue;
    CHECK_EQ(TextOf(CSPRNG::GenerateRawData(BytesOf("f"), 8, RAW_DATA_UNIT_BITS,
                                            CSPRNG::RAW_BINARY, NO_GROUPING, UPPERCASE,
                                            binaryValue)),
             std::string("01100110"));

    std::vector<uint8_t> crockfordInput = BytesOf("foobar");
    crockfordInput.push_back(0x00);
    CHECK_EQ(EncodeBytes(CSPRNG::RAW_CROCKFORD32, crockfordInput, 6),
             std::string("CSQPYRK1E8"));
}

TEST(RawDataDigitsRejectBiasedBytes) {
    const CSPRNG::RawDataLayout layout = CSPRNG::GetRawDataLayout(CSPRNG::RAW_DECIMAL, 3);
    CHECK_EQ(layout.characterCount, uint64_t(1));
    std::vector<uint8_t> bytes(static_cast<size_t>(layout.randomByteCount), 0);
    bytes[0] = 250;
    bytes[1] = 255;
    bytes[2] = 7;
    std::vector<uint8_t> binaryValue;
    CHECK_EQ(TextOf(CSPRNG::GenerateRawData(bytes, 3, RAW_DATA_UNIT_BITS, CSPRNG::RAW_DECIMAL,
                                            NO_GROUPING, UPPERCASE, binaryValue)),
             std::string("7"));
    CHECK(binaryValue == std::vector<uint8_t>{7});
}

TEST(UuidV4SetsVersionAndVariant) {
    std::vector<uint8_t> binaryValue;
    CHECK_EQ(TextOf(CSPRNG::GenerateUUIDv4(std::vector<uint8_t>(16, 0x00), false, true,
                                           binaryValue)),
             std::string("00000000-0000-4000-8000-000000000000"));
    CHECK_EQ(TextOf(CSPRNG::GenerateUUIDv4(std::vector<uint8_t>(16, 0xFF), true, false,
                                           binaryValue)),
             std::string("FFFFFFFFFFFF4FFFBFFFFFFFFFFFFFFF"));
    CHECK(CSPRNG::GenerateUUIDv4(std::vector<uint8_t>(15, 0x00), false, true, binaryValue)
              .empty());
}

TEST(UuidV7IsTimeOrderedAndIncreasing) {
    const int orderings[] = {UUIDV7_DEDICATED_COUNTER, UUIDV7_MONOTONIC_RANDOM};
    for (int ordering : orderings) {
        CSPRNG::UUIDv7Options options;
        options.ordering = ordering;
        CSPRNG::UUIDv7State state;
        std::vector<uint8_t> binaryValue;
        std::string previous;
        for (uint64_t i = 0; i < 200; i++) {
            const std::string uuid = TextOf(CSPRNG::GenerateUUIDv7(
                Tests::RandomBytes(100 + i, 16), false, true, options, state, binaryValue));
            CHECK_EQ(uuid.size(), size_t(36));
            CHECK_EQ(uuid[14], '7');
            CHECK(uuid[19] == '8' || uuid[19] == '9' || uuid[19] == 'a' || uuid[19] == 'b');
            CHECK(uuid > previous);
            const uint64_t timestampMs = UuidTimestampMs(uuid);
            CHECK(timestampMs + 10000 > NowMs() && timestampMs < NowMs() + 10000);
            previous = uuid;
        }
    }
}

TEST(OneTimePadKeyRejectsBiasedBytes) {
    std::vector<char> key;
    CHECK(CSPRNG::GenerateOneTimePadKey({252, 0, 64}, 2, key));
    CHECK_EQ(TextOf(key), std::string("01"));
    CHECK(!CSPRNG::GenerateOneTimePadKey({252, 253, 254, 255}, 1, key));
    CHECK(key.empty());
}

TEST(OneTimePadTextDecryptsWithItsKey) {
    const char message[] = "Hello World 2026";
    const size_t length = strlen(message);
    std::vector<char> key;
    std::vector<char> ciphertext;
    std::string error;
    CHECK(CSPRNG::GenerateOneTimePadText(Tests::RandomBytes(31, 4 * length), message, length,
                                         key, ciphertext, error));
    CHECK_EQ(key.size(), length + 1);
    CHECK_EQ(ciphertext.size(), length + 1);

    size_t wrongCharacters = 0;
    for (size_t i = 0; i < length && key.size() > length && ciphertext.size() > length; i++) {
        const int decrypted =
            (OneTimePadIndex(ciphertext[i]) - OneTimePadIndex(key[i]) +
             CSPRNG::ONE_TIME_PAD_ALPHABET_SIZE) %
            CSPRNG::ONE_TIME_PAD_ALPHABET_SIZE;
        if (CSPRNG::ONE_TIME_PAD_ALPHABET[decrypted] != message[i])
            wrongCharacters++;
    }
    CHECK_EQ(wrongCharacters, size_t(0));

    CHECK(!CSPRNG::GenerateOneTimePadText(Tests::RandomBytes(31, 64), "Hi!", 3, key, ciphertext,
                                          error));
    CHECK(!error.empty());
}

TEST(OneTimePadFileIsXorWithTheKey) {
    const std::vector<uint8_t> fileData = {0x01, 0x02, 0x03};
    std::vector<char> key;
    std::vector<char> ciphertext;
    CHECK(CSPRNG::GenerateOneTimePadFile({0xFF, 0x0F, 0x00, 0x99}, fileData, key, ciphertext));
    CHECK(key == (std::vector<char>{'\xFF', '\x0F', '\x00'}));
    CHECK(ciphertext == (std::vector<char>{'\xFE', '\x0D', '\x03'}));
    CHECK(!CSPRNG::GenerateOneTimePadFile({0xFF, 0x0F}, fileData, key, ciphertext));
}
