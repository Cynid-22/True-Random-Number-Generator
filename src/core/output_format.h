#pragma once

enum OutputFormatId : int {
    FORMAT_DECIMAL = 0,
    FORMAT_INTEGER = 1,
    FORMAT_RANDOM_CHARACTERS = 3,
    FORMAT_RAW_DATA = 4,
    FORMAT_PASSPHRASE = 5,
    FORMAT_ONE_TIME_PAD = 6,
    FORMAT_UUID_V4 = 7,
    FORMAT_UUID_V7 = 8,
    FORMAT_LIST_PICK = 9,
    FORMAT_LIST_SHUFFLE = 10,
    FORMAT_SECRET_KEY = 11,
    FORMAT_NONCE = 12,
    FORMAT_PRIVATE_KEY = 13,
    FORMAT_DICE = 14,
    FORMAT_COIN_FLIP = 15,
    FORMAT_DEAL_CARDS = 16,
    FORMAT_NANOID = 17,
    FORMAT_ULID = 18,
    FORMAT_MAC_ADDRESS = 19,
    FORMAT_DATE_TIME = 20,
    FORMAT_COLOR = 21
};

inline bool IsListFormat(int format) {
    return format == FORMAT_LIST_PICK || format == FORMAT_LIST_SHUFFLE;
}

enum KeyKind : int {
    KEY_KIND_SECRET_KEY = 0,
    KEY_KIND_NONCE = 1,
    KEY_KIND_PRIVATE_KEY = 2,
    KEY_KIND_COUNT = 3
};

inline bool IsKeyFormat(int format) {
    return format == FORMAT_SECRET_KEY || format == FORMAT_NONCE ||
           format == FORMAT_PRIVATE_KEY;
}

inline int KeyKindOf(int format) {
    switch (format) {
    case FORMAT_NONCE:
        return KEY_KIND_NONCE;
    case FORMAT_PRIVATE_KEY:
        return KEY_KIND_PRIVATE_KEY;
    default:
        return KEY_KIND_SECRET_KEY;
    }
}

enum KeyEncoding : int {
    KEY_ENCODING_HEX = 0,
    KEY_ENCODING_BASE64 = 1,
    KEY_ENCODING_BASE64URL = 2,
    KEY_ENCODING_JWK = 3,
    KEY_ENCODING_PEM = 4,
    KEY_ENCODING_COUNT = 5
};

enum CoinStyle : int {
    COIN_STYLE_WORDS = 0,
    COIN_STYLE_LETTERS = 1,
    COIN_STYLE_DIGITS = 2,
    COIN_STYLE_COUNT = 3
};

enum CardDeck : int {
    CARD_DECK_STANDARD = 0,
    CARD_DECK_WITH_JOKERS = 1,
    CARD_DECK_PIQUET = 2,
    CARD_DECK_EUCHRE = 3,
    CARD_DECK_COUNT = 4
};

enum NanoIdAlphabet : int {
    NANOID_ALPHABET_URL_SAFE = 0,
    NANOID_ALPHABET_ALPHANUMERIC = 1,
    NANOID_ALPHABET_LOWERCASE = 2,
    NANOID_ALPHABET_NO_LOOKALIKES = 3,
    NANOID_ALPHABET_HEX = 4,
    NANOID_ALPHABET_NUMBERS = 5,
    NANOID_ALPHABET_CUSTOM = 6,
    NANOID_ALPHABET_COUNT = 7
};

enum UlidOrdering : int {
    ULID_MONOTONIC_RANDOM = 0,
    ULID_MONOTONIC_PLUS_ONE = 1,
    ULID_FULLY_RANDOM = 2,
    ULID_ORDERING_COUNT = 3
};

enum MacSeparator : int {
    MAC_SEPARATOR_COLON = 0,
    MAC_SEPARATOR_HYPHEN = 1,
    MAC_SEPARATOR_DOT = 2,
    MAC_SEPARATOR_NONE = 3,
    MAC_SEPARATOR_COUNT = 4
};

enum DateTimeResolution : int {
    DATE_TIME_DAY = 0,
    DATE_TIME_MINUTE = 1,
    DATE_TIME_SECOND = 2,
    DATE_TIME_MILLISECOND = 3,
    DATE_TIME_RESOLUTION_COUNT = 4
};

enum DateTimeStyle : int {
    DATE_TIME_STYLE_ISO = 0,
    DATE_TIME_STYLE_SPACED = 1,
    DATE_TIME_STYLE_UNIX = 2,
    DATE_TIME_STYLE_COUNT = 3
};

enum ColorNotation : int {
    COLOR_HEX = 0,
    COLOR_RGB = 1,
    COLOR_HSL = 2,
    COLOR_NOTATION_COUNT = 3
};

enum CharacterCategory : int {
    CHARACTER_NUMBERS = 0,
    CHARACTER_UPPERCASE = 1,
    CHARACTER_LOWERCASE = 2,
    CHARACTER_SPECIAL = 3,
    CHARACTER_CATEGORY_COUNT = 4
};

enum RawDataUnit : int {
    RAW_DATA_UNIT_BITS = 0,
    RAW_DATA_UNIT_BYTES = 1
};

enum UuidV7Ordering : int {
    UUIDV7_DEDICATED_COUNTER = 0,
    UUIDV7_MONOTONIC_RANDOM = 1,
    UUIDV7_FULLY_RANDOM = 2
};

enum PassphraseWordList : int {
    WORD_LIST_NORDPASS = 0,
    WORD_LIST_EFF_LARGE = 1,
    WORD_LIST_BIP39_ENGLISH = 2,
    WORD_LIST_NICEWARE = 3,
    WORD_LIST_CARDWARE = 4,
    WORD_LIST_NSA_RANDPASSGEN = 5,
    WORD_LIST_COUNT = 6
};

enum PassphraseCase : int {
    PASSPHRASE_LOWERCASE = 0,
    PASSPHRASE_TITLE_CASE = 1,
    PASSPHRASE_UPPERCASE = 2,
    PASSPHRASE_CASE_COUNT = 3
};

enum OneTimePadInput : int {
    ONE_TIME_PAD_NO_RESULT = -1,
    ONE_TIME_PAD_TEXT_INPUT = 0,
    ONE_TIME_PAD_FILE_INPUT = 1,
    ONE_TIME_PAD_MESSAGE_LENGTH_INPUT = 2
};
