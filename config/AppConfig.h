#pragma once

#include <cstddef>
#include <climits>

namespace AppConfig {
    constexpr float MINIMUM_ENTROPY_BITS = 512.0f;
    constexpr int SECURITY_STRENGTH_BITS = 256;

    constexpr int DECIMAL_MIN_DIGITS = 1;
    constexpr int DECIMAL_MAX_DIGITS = INT_MAX;

    constexpr int RANDOM_CHARACTERS_MIN_LENGTH = 1;
    constexpr int RANDOM_CHARACTERS_MAX_LENGTH = INT_MAX;
    constexpr int RANDOM_CHARACTERS_MAX_LENGTH_WITH_MINIMUMS = 512;
    constexpr size_t RANDOM_CHARACTERS_MINIMUM_DRAWS_PER_ITEM = 4;
    constexpr unsigned RANDOM_CHARACTERS_MINIMUM_MAX_RETRIES = 16;
    constexpr size_t RANDOM_CHARACTERS_CUSTOM_SET_MAX_BYTES = 128;
    constexpr size_t RANDOM_CHARACTERS_EXCLUDED_MAX_BYTES = 128;
    constexpr size_t RANDOM_CHARACTERS_MIN_POOL_SIZE = 2;

    constexpr int RAW_DATA_MIN_AMOUNT = 1;
    constexpr int RAW_DATA_MAX_AMOUNT = INT_MAX;

    constexpr int OUTPUT_MIN_QUANTITY = 1;
    constexpr int OUTPUT_MAX_QUANTITY = INT_MAX;

    constexpr int UUIDV7_MIN_COUNTER_BITS = 1;
    constexpr int UUIDV7_MAX_COUNTER_BITS = 42;
    constexpr int UUIDV7_WARN_COUNTER_BITS = 32;
    constexpr int UUIDV7_MIN_INCREMENT_BITS = 1;
    constexpr int UUIDV7_MAX_INCREMENT_BITS = 48;
    constexpr int UUIDV7_WARN_INCREMENT_BITS = 12;

    constexpr int NANOID_MIN_LENGTH = 1;
    constexpr int NANOID_MAX_LENGTH = 4096;
    constexpr size_t NANOID_MIN_ALPHABET_SIZE = 2;
    constexpr size_t NANOID_ALPHABET_MAX_BYTES = 128;

    constexpr int ULID_MIN_INCREMENT_BITS = 1;
    constexpr int ULID_MAX_INCREMENT_BITS = 48;
    constexpr int ULID_WARN_INCREMENT_BITS = 12;

    constexpr int KEY_MIN_CUSTOM_BYTES = 1;
    constexpr int KEY_MAX_CUSTOM_BYTES = 4096;
    constexpr unsigned KEY_MAX_RETRIES = 8;

    constexpr size_t DICE_NOTATION_MAX_BYTES = 64;
    constexpr int DICE_MAX_COUNT = 1000;
    constexpr long long DICE_MAX_SIDES = 1000000;
    constexpr long long DICE_MAX_NUMBER = 1000000000;
    constexpr int DICE_MAX_TERMS = 20;
    constexpr int DICE_MAX_TOTAL_DICE = 10000;
    constexpr size_t DICE_MAX_ROLLED_PER_ITEM = 100000;

    constexpr int COIN_MIN_FLIPS = 1;
    constexpr int COIN_MAX_FLIPS = 100000;

    constexpr size_t DATE_TIME_TEXT_MAX_BYTES = 32;

    constexpr int CARD_MIN_DECKS = 1;
    constexpr int CARD_MAX_DECKS = 8;

    constexpr int ONE_TIME_PAD_MIN_MESSAGE_LENGTH = 1;
    constexpr int ONE_TIME_PAD_MAX_MESSAGE_LENGTH = INT_MAX;

    constexpr int PASSPHRASE_MIN_WORDS = 1;
    constexpr int PASSPHRASE_MAX_WORDS = 32767;
    constexpr int PASSPHRASE_MAX_NUMBERS_PER_WORD = 2;
    constexpr size_t WORD_LIST_MIN_WORDS = 2;
    constexpr size_t WORD_LIST_MAX_WORDS = size_t(1) << 24;

    constexpr long long INTEGER_RANGE_MIN = LLONG_MIN;
    constexpr long long INTEGER_RANGE_MAX = LLONG_MAX;

    constexpr size_t REJECTION_MIN_BYTES_PER_ITEM = 64;
    constexpr unsigned INTEGER_MAX_RETRIES = 4;

    constexpr size_t KEYSTROKE_PREVIEW_MAX_CHARACTERS = 500;
    constexpr size_t PASSPHRASE_SEPARATOR_MAX_BYTES = 16;
    constexpr size_t ONE_TIME_PAD_MESSAGE_MAX_BYTES = 1024 * 1024;
    constexpr size_t MAX_UTF8_BYTES_PER_UTF16_CHAR = 3;
    constexpr size_t ONE_TIME_PAD_FILE_PATH_MAX_CHARS = 1024;
    constexpr size_t ONE_TIME_PAD_FILE_PATH_MAX_BYTES =
        ONE_TIME_PAD_FILE_PATH_MAX_CHARS * MAX_UTF8_BYTES_PER_UTF16_CHAR + 1;

    constexpr size_t LIST_TEXT_MAX_BYTES = 1024 * 1024;
    constexpr size_t LIST_SEPARATOR_MAX_BYTES = 16;
    constexpr int LIST_MIN_WEIGHT = 0;
    constexpr int LIST_MAX_WEIGHT = 1000000;
    constexpr int LIST_DEFAULT_WEIGHT = 1;
}
