#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "../crypto/secure_mem.h"
#include "../../config/AppConfig.h"
#include "list_item_weights.h"
#include "output_format.h"

struct OutputSettings {
    OutputSettings() {
        passphraseSeparator.assign(AppConfig::PASSPHRASE_SEPARATOR_MAX_BYTES, '\0');
        passphraseSeparator[0] = '-';
        oneTimePadMessage.assign(AppConfig::ONE_TIME_PAD_MESSAGE_MAX_BYTES, '\0');
        oneTimePadFilePath.assign(AppConfig::ONE_TIME_PAD_FILE_PATH_MAX_BYTES, '\0');
        listText.assign(AppConfig::LIST_TEXT_MAX_BYTES, '\0');
        listSeparator.assign(AppConfig::LIST_SEPARATOR_MAX_BYTES, '\0');
        listSeparator[0] = ',';
        listSeparator[1] = ' ';
        diceNotation.assign(AppConfig::DICE_NOTATION_MAX_BYTES, '\0');
        diceNotation[0] = '3';
        diceNotation[1] = 'd';
        diceNotation[2] = '6';
        nanoIdCustomAlphabet.assign(AppConfig::NANOID_ALPHABET_MAX_BYTES, '\0');
        randomCharactersCustomSet.assign(AppConfig::RANDOM_CHARACTERS_CUSTOM_SET_MAX_BYTES, '\0');
        randomCharactersExcluded.assign(AppConfig::RANDOM_CHARACTERS_EXCLUDED_MAX_BYTES, '\0');
        AssignDateTimeText(dateTimeStart, DEFAULT_DATE_TIME_START);
        AssignDateTimeText(dateTimeEnd, DEFAULT_DATE_TIME_END);
    }

    OutputSettings(const OutputSettings&) = default;
    OutputSettings(OutputSettings&&) = default;
    OutputSettings& operator=(const OutputSettings&) = default;
    OutputSettings& operator=(OutputSettings&&) = default;

    ~OutputSettings() {
        Crypto::SecureClearVector(oneTimePadMessage);
        Crypto::SecureClearVector(oneTimePadFilePath);
        Crypto::SecureClearVector(passphraseSeparator);
        Crypto::SecureClearVector(listText);
        Crypto::SecureClearVector(listSeparator);
        Crypto::SecureClearVector(diceNotation);
        Crypto::SecureClearVector(nanoIdCustomAlphabet);
        Crypto::SecureClearVector(randomCharactersCustomSet);
        Crypto::SecureClearVector(randomCharactersExcluded);
        Crypto::SecureClearVector(dateTimeStart);
        Crypto::SecureClearVector(dateTimeEnd);
    }

    static constexpr char DEFAULT_DATE_TIME_START[] = "2000-01-01";
    static constexpr char DEFAULT_DATE_TIME_END[] = "2099-12-31";

    static void AssignDateTimeText(std::vector<char>& buffer, const char* text) {
        buffer.assign(AppConfig::DATE_TIME_TEXT_MAX_BYTES, '\0');
        for (size_t i = 0; text[i] != '\0' && i + 1 < buffer.size(); i++)
            buffer[i] = text[i];
    }

    int outputFormat = FORMAT_DECIMAL;

    int outputQuantity = 1;
    bool blankLineBetweenItems = false;
    bool numberListItems = false;

    int decimalDigits = 16;
    long long integerMin = 0;
    long long integerMax = 100;
    int randomCharactersLength = 16;
    bool includeNumbers = true;
    bool includeUppercase = true;
    bool includeLowercase = true;
    bool includeSpecial = false;
    std::array<int, CHARACTER_CATEGORY_COUNT> randomCharactersMinimums{};
    bool randomCharactersUseCustomSet = false;
    std::vector<char> randomCharactersCustomSet;
    bool randomCharactersExcludeLookAlikes = false;
    std::vector<char> randomCharactersExcluded;
    int rawDataAmount = 256;
    int rawDataUnit = RAW_DATA_UNIT_BITS;
    int rawDataEncoding = 0;
    static constexpr int RAW_DATA_ENCODING_COUNT = 14;
    static constexpr std::array<bool, RAW_DATA_ENCODING_COUNT> DEFAULT_RAW_DATA_GROUPING_ENABLED = {false, false, true, false, false, false, false, false, false, false, false, false, false, false};
    static constexpr std::array<int, RAW_DATA_ENCODING_COUNT>  DEFAULT_RAW_DATA_GROUP_SIZE       = {4,     4,     8,    4,     4,     4,     8,     4,     4,     3,     4,     4,     4,     5};
    static constexpr std::array<bool, RAW_DATA_ENCODING_COUNT> DEFAULT_RAW_DATA_UPPERCASE        = {true,  false, false, false, false, false, true,  true,  false, true,  false, false, false, false};
    std::array<bool, RAW_DATA_ENCODING_COUNT> rawDataGroupingEnabled = DEFAULT_RAW_DATA_GROUPING_ENABLED;
    std::array<int, RAW_DATA_ENCODING_COUNT> rawDataGroupSize = DEFAULT_RAW_DATA_GROUP_SIZE;
    std::array<bool, RAW_DATA_ENCODING_COUNT> rawDataUppercase = DEFAULT_RAW_DATA_UPPERCASE;

    bool uuidUppercase = false;
    bool uuidHyphens = true;
    int uuidV7Ordering = UUIDV7_DEDICATED_COUNTER;
    int uuidV7CounterBits = 12;
    int uuidV7IncrementBits = 32;

    int nanoIdAlphabet = NANOID_ALPHABET_URL_SAFE;
    std::vector<char> nanoIdCustomAlphabet;
    int nanoIdLength = 21;

    int ulidOrdering = ULID_MONOTONIC_RANDOM;
    int ulidIncrementBits = 32;
    bool ulidLowercase = false;

    int macSeparator = MAC_SEPARATOR_COLON;
    bool macUppercase = false;

    std::vector<char> dateTimeStart;
    std::vector<char> dateTimeEnd;
    int dateTimeResolution = DATE_TIME_SECOND;
    int dateTimeStyle = DATE_TIME_STYLE_ISO;

    int colorNotation = COLOR_HEX;
    bool colorUppercase = false;

    std::array<int, KEY_KIND_COUNT> keyAlgorithm{};
    std::array<int, KEY_KIND_COUNT> keyEncoding = {KEY_ENCODING_HEX, KEY_ENCODING_HEX, KEY_ENCODING_PEM};
    std::array<int, KEY_KIND_COUNT> keyCustomByteCount = {32, 12, 32};
    bool keyHexUppercase = false;

    std::vector<char> diceNotation;
    bool diceShowRolls = true;

    int coinFlipsPerItem = 1;
    int coinStyle = COIN_STYLE_WORDS;
    bool coinShowTally = false;

    int cardDeck = CARD_DECK_STANDARD;
    int cardDeckCount = 1;
    int cardHands = 1;
    int cardsPerHand = 5;
    bool cardSuitSymbols = true;
    bool cardSortHands = false;

    int passphraseWordList = WORD_LIST_NORDPASS;
    int passphraseWordCount = 6;
    int passphraseNumberCount = 0;
    int passphraseCase = PASSPHRASE_LOWERCASE;
    std::vector<char> passphraseSeparator;

    std::vector<char> oneTimePadMessage;
    std::vector<char> oneTimePadFilePath;
    long long oneTimePadFileSize = 0;
    uint64_t oneTimePadFileLastWriteTime = 0;
    int oneTimePadMessageLength = 16;
    int oneTimePadInputMode = ONE_TIME_PAD_TEXT_INPUT;

    std::vector<char> listText;
    bool listOneItemPerLine = true;
    std::vector<char> listSeparator;
    bool listTrimSpaces = true;
    bool listAllowRepeats = false;
    bool listRemovePicked = false;
    bool listUseWeights = false;
    ListItemWeights listItemWeights;
    bool shuffleListInPlace = false;
};
