#include "identifier_formats.h"
#include "../../../config/AppConfig.h"
#include "../../core/output_format.h"
#include "cancellation.h"
#include "raw_data_format.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <windows.h>

namespace CSPRNG {

struct NanoIdAlphabetPreset {
  const char *name;
  const char *characters;
};

static const NanoIdAlphabetPreset NANOID_ALPHABETS[] = {
    {"URL-safe: A-Z a-z 0-9 _ -",
     "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-"},
    {"Alphanumeric: 0-9 A-Z a-z",
     "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"},
    {"Lowercase: 0-9 a-z", "0123456789abcdefghijklmnopqrstuvwxyz"},
    {"No look-alikes", "346789ABCDEFGHJKLMNPQRTUVWXYabcdefghijkmnpqrtwxyz"},
    {"Hexadecimal: 0-9 a-f", "0123456789abcdef"},
    {"Numbers: 0-9", "0123456789"},
    {"Custom", ""},
};
static_assert(sizeof(NANOID_ALPHABETS) / sizeof(NANOID_ALPHABETS[0]) == NANOID_ALPHABET_COUNT,
              "every NanoID alphabet needs a preset");

static constexpr unsigned char FIRST_ALPHABET_CHARACTER = '!';
static constexpr unsigned char LAST_ALPHABET_CHARACTER = '~';
static constexpr double NANOID_BUDGET_SPREADS = 6.0;
static constexpr int NANOID_CANCEL_CHECK_MASK = 0x3FF;

static int ValidNanoIdAlphabet(int alphabet) {
  return (alphabet >= 0 && alphabet < NANOID_ALPHABET_COUNT) ? alphabet
                                                             : NANOID_ALPHABET_URL_SAFE;
}

const char *NanoIdAlphabetName(int alphabet) {
  return NANOID_ALPHABETS[ValidNanoIdAlphabet(alphabet)].name;
}

std::string NanoIdAlphabetOf(const OutputSettings &settings) {
  const int alphabet = ValidNanoIdAlphabet(settings.nanoIdAlphabet);
  if (alphabet != NANOID_ALPHABET_CUSTOM)
    return NANOID_ALPHABETS[alphabet].characters;
  const std::vector<char> &custom = settings.nanoIdCustomAlphabet;
  if (custom.empty())
    return "";
  return std::string(custom.data(), strnlen(custom.data(), custom.size()));
}

int NanoIdLengthOf(const OutputSettings &settings) {
  return std::clamp(settings.nanoIdLength, AppConfig::NANOID_MIN_LENGTH,
                    AppConfig::NANOID_MAX_LENGTH);
}

std::string NanoIdAlphabetError(const std::string &alphabet) {
  bool seen[BYTE_VALUE_COUNT] = {};
  for (const char character : alphabet) {
    const unsigned char code = static_cast<unsigned char>(character);
    if (code < FIRST_ALPHABET_CHARACTER || code > LAST_ALPHABET_CHARACTER)
      return "The alphabet can only use printable ASCII characters, without spaces.";
    if (seen[code])
      return std::string("The alphabet has \"") + character +
             "\" more than once. Each character can appear only once, or it "
             "would come up more often than the others.";
    seen[code] = true;
  }
  if (alphabet.size() < AppConfig::NANOID_MIN_ALPHABET_SIZE)
    return "The alphabet needs at least 2 different characters.";
  return "";
}

std::string NanoIdError(const OutputSettings &settings) {
  if (settings.outputFormat != FORMAT_NANOID)
    return "";
  return NanoIdAlphabetError(NanoIdAlphabetOf(settings));
}

double NanoIdBits(size_t alphabetSize, int length) {
  if (alphabetSize < 2 || length < 1)
    return 0.0;
  return static_cast<double>(length) * std::log2(static_cast<double>(alphabetSize));
}

size_t NanoIdByteBudget(size_t alphabetSize, int length) {
  if (alphabetSize < 2 || alphabetSize > BYTE_VALUE_COUNT || length < 1)
    return 0;
  const double acceptance =
      static_cast<double>(DigitDrawAcceptBelow(static_cast<unsigned>(alphabetSize))) /
      BYTE_VALUE_COUNT;
  const double expectedBytes = length / acceptance;
  const double spread = std::sqrt(length * (1.0 - acceptance)) / acceptance;
  return static_cast<size_t>(std::ceil(expectedBytes + NANOID_BUDGET_SPREADS * spread));
}

double IdsBeforeCollisionChanceLog2(double bitsPerId, double chance) {
  return bitsPerId / 2.0 + 0.5 * std::log2(-2.0 * std::log1p(-chance));
}

std::vector<char> GenerateNanoId(UniformDraws &draws, const std::string &alphabet,
                                 int length, std::vector<uint8_t> &binaryValue) {
  const std::string alphabetError = NanoIdAlphabetError(alphabet);
  if (!alphabetError.empty())
    throw std::runtime_error("NanoID: " + alphabetError);
  if (length < 1)
    throw std::runtime_error("NanoID: the length must be at least 1.");

  const unsigned radix = static_cast<unsigned>(alphabet.size());
  const size_t characterCount = static_cast<size_t>(length);
  binaryValue.clear();
  std::vector<char> id;
  try {
    Crypto::ReserveWithoutLeavingCopies(id, characterCount);
    Crypto::ReserveWithoutLeavingCopies(binaryValue, characterCount);
    for (size_t i = 0; i < characterCount; i++) {
      if ((i & NANOID_CANCEL_CHECK_MASK) == 0)
        ThrowIfGenerationCancelled();
      const unsigned digit = draws.DigitBelow(radix);
      id.push_back(alphabet[digit]);
      binaryValue.push_back(static_cast<uint8_t>(digit));
    }
  } catch (...) {
    Crypto::SecureClearVector(id);
    Crypto::SecureClearVector(binaryValue);
    throw;
  }
  return id;
}

static const char *const ULID_ORDERING_NAMES[ULID_ORDERING_COUNT] = {
    "Monotonic random", "Monotonic +1 (ULID spec)", "None: Fully random"};

static constexpr uint64_t ULID_RANDOM_HIGH_MASK = 0xFFFF;
static constexpr int ULID_TIMESTAMP_BYTE_COUNT = 6;
static constexpr int CROCKFORD_BITS_PER_CHARACTER = 5;
static constexpr int ULID_LEADING_PAD_BITS =
    static_cast<int>(ULID_TEXT_LENGTH) * CROCKFORD_BITS_PER_CHARACTER -
    static_cast<int>(ULID_BYTE_COUNT) * 8;

UlidOptions UlidOptionsOf(const OutputSettings &settings) {
  UlidOptions options;
  options.ordering = (settings.ulidOrdering >= 0 && settings.ulidOrdering < ULID_ORDERING_COUNT)
                         ? settings.ulidOrdering
                         : ULID_MONOTONIC_RANDOM;
  options.incrementBits = std::clamp(settings.ulidIncrementBits,
                                     AppConfig::ULID_MIN_INCREMENT_BITS,
                                     AppConfig::ULID_MAX_INCREMENT_BITS);
  options.lowercase = settings.ulidLowercase;
  return options;
}

const char *UlidOrderingName(int ordering) {
  return ULID_ORDERING_NAMES[(ordering >= 0 && ordering < ULID_ORDERING_COUNT)
                                 ? ordering
                                 : ULID_MONOTONIC_RANDOM];
}

double UlidBits(int ordering) {
  return ordering == ULID_FULLY_RANDOM ? ULID_RANDOM_BITS : ULID_RANDOM_BITS - 1;
}

uint64_t CurrentUnixMilliseconds() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::system_clock::now().time_since_epoch())
                                   .count());
}

static uint64_t BigEndianValue(const uint8_t *bytes, size_t count) {
  uint64_t value = 0;
  for (size_t i = 0; i < count; i++)
    value = (value << 8) | bytes[i];
  return value;
}

static std::vector<char> UlidText(const uint8_t (&ulidBytes)[ULID_BYTE_COUNT],
                                  bool lowercase) {
  const char *alphabet = CrockfordBase32Alphabet();
  std::vector<char> text;
  Crypto::ReserveWithoutLeavingCopies(text, ULID_TEXT_LENGTH);
  for (size_t c = 0; c < ULID_TEXT_LENGTH; c++) {
    unsigned value = 0;
    for (int b = 0; b < CROCKFORD_BITS_PER_CHARACTER; b++) {
      const int bit = static_cast<int>(c) * CROCKFORD_BITS_PER_CHARACTER + b -
                      ULID_LEADING_PAD_BITS;
      value <<= 1;
      if (bit >= 0)
        value |= (ulidBytes[bit / 8] >> (7 - bit % 8)) & 1u;
    }
    const unsigned char character = static_cast<unsigned char>(alphabet[value]);
    text.push_back(static_cast<char>(lowercase ? tolower(character) : character));
  }
  return text;
}

std::vector<char> GenerateUlid(const std::vector<uint8_t> &randomBytes,
                               const UlidOptions &options, uint64_t nowMs,
                               UlidState &state, std::vector<uint8_t> &binaryValue) {
  binaryValue.clear();
  if (randomBytes.size() < ULID_BYTE_COUNT)
    return {};

  const uint8_t *bytes = randomBytes.data();
  const uint64_t freshHigh = BigEndianValue(bytes, 2);
  const uint64_t freshLow = BigEndianValue(bytes + 2, ULID_RANDOM_BYTE_COUNT - 2);
  const uint64_t incrementSource =
      BigEndianValue(bytes + ULID_RANDOM_BYTE_COUNT, ULID_INCREMENT_BYTE_COUNT);

  const bool isNewMillisecond = !state.hasLastTimestamp || nowMs > state.lastTimestampMs;
  if (isNewMillisecond) {
    state.lastTimestampMs = nowMs;
    state.hasLastTimestamp = true;
  }

  uint64_t randomHigh = freshHigh;
  uint64_t randomLow = freshLow;
  if (options.ordering != ULID_FULLY_RANDOM) {
    bool reseed = isNewMillisecond;
    if (!reseed) {
      const int incrementBits = std::clamp(options.incrementBits,
                                           AppConfig::ULID_MIN_INCREMENT_BITS,
                                           AppConfig::ULID_MAX_INCREMENT_BITS);
      const uint64_t increment =
          options.ordering == ULID_MONOTONIC_PLUS_ONE
              ? 1
              : (incrementSource & ((1ULL << incrementBits) - 1)) + 1;
      state.randomLow += increment;
      if (state.randomLow < increment)
        state.randomHigh++;
      if (state.randomHigh > ULID_RANDOM_HIGH_MASK) {
        state.lastTimestampMs++;
        reseed = true;
      }
    }
    if (reseed) {
      state.randomHigh = freshHigh & (ULID_RANDOM_HIGH_MASK >> 1);
      state.randomLow = freshLow;
    }
    randomHigh = state.randomHigh;
    randomLow = state.randomLow;
  }

  uint8_t ulidBytes[ULID_BYTE_COUNT];
  for (int i = 0; i < ULID_TIMESTAMP_BYTE_COUNT; i++)
    ulidBytes[i] = static_cast<uint8_t>(state.lastTimestampMs >> (40 - 8 * i));
  ulidBytes[6] = static_cast<uint8_t>(randomHigh >> 8);
  ulidBytes[7] = static_cast<uint8_t>(randomHigh);
  for (int i = 8; i < 16; i++)
    ulidBytes[i] = static_cast<uint8_t>(randomLow >> (8 * (15 - i)));

  std::vector<char> text = UlidText(ulidBytes, options.lowercase);
  binaryValue.assign(ulidBytes, ulidBytes + ULID_BYTE_COUNT);
  SecureZeroMemory(ulidBytes, sizeof(ulidBytes));
  return text;
}

static const char *const MAC_SEPARATOR_NAMES[MAC_SEPARATOR_COUNT] = {
    "Colons", "Hyphens", "Dots (Cisco)", "None"};

static constexpr uint8_t MAC_MULTICAST_BIT = 0x01;
static constexpr uint8_t MAC_LOCALLY_ADMINISTERED_BIT = 0x02;

const char *MacSeparatorName(int separator) {
  return MAC_SEPARATOR_NAMES[(separator >= 0 && separator < MAC_SEPARATOR_COUNT)
                                 ? separator
                                 : MAC_SEPARATOR_COLON];
}

std::vector<char> GenerateMacAddress(const std::vector<uint8_t> &randomBytes,
                                     int separator, bool uppercase,
                                     std::vector<uint8_t> &binaryValue) {
  binaryValue.clear();
  if (randomBytes.size() < MAC_ADDRESS_BYTE_COUNT)
    return {};
  if (separator < 0 || separator >= MAC_SEPARATOR_COUNT)
    separator = MAC_SEPARATOR_COLON;

  uint8_t address[MAC_ADDRESS_BYTE_COUNT];
  std::copy(randomBytes.begin(), randomBytes.begin() + MAC_ADDRESS_BYTE_COUNT, address);
  address[0] = static_cast<uint8_t>((address[0] & ~MAC_MULTICAST_BIT) |
                                    MAC_LOCALLY_ADMINISTERED_BIT);

  const char *hexDigits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
  std::vector<char> text;
  Crypto::ReserveWithoutLeavingCopies(text, MAC_ADDRESS_BYTE_COUNT * 3);
  for (size_t i = 0; i < MAC_ADDRESS_BYTE_COUNT; i++) {
    if (i > 0 && separator == MAC_SEPARATOR_COLON)
      text.push_back(':');
    else if (i > 0 && separator == MAC_SEPARATOR_HYPHEN)
      text.push_back('-');
    else if (i > 0 && i % 2 == 0 && separator == MAC_SEPARATOR_DOT)
      text.push_back('.');
    text.push_back(hexDigits[address[i] >> 4]);
    text.push_back(hexDigits[address[i] & 0x0F]);
  }
  binaryValue.assign(address, address + MAC_ADDRESS_BYTE_COUNT);
  SecureZeroMemory(address, sizeof(address));
  return text;
}

}
