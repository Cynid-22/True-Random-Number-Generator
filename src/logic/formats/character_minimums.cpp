#include "character_minimums.h"
#include "../../../config/AppConfig.h"
#include "../../core/output_settings.h"
#include "../../crypto/secure_mem.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <windows.h>

namespace CSPRNG {

namespace CharacterMinimumsInternal {

constexpr const char *CATEGORY_CHARACTERS[CHARACTER_CATEGORY_COUNT] = {
    "0123456789", "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz",
    "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"};
constexpr const char *CATEGORY_NAMES[CHARACTER_CATEGORY_COUNT] = {
    "0-9", "A-Z", "a-z", "Special"};
constexpr const char *LOOK_ALIKE_CHARACTERS = "0Oo1lI5S";
constexpr int MAX_LENGTH = AppConfig::RANDOM_CHARACTERS_MAX_LENGTH_WITH_MINIMUMS;
constexpr size_t MAX_BITS_PER_CHARACTER = 7;
constexpr size_t MAX_CHARACTER_SET_SIZE = 94;
static_assert(MAX_CHARACTER_SET_SIZE < (size_t(1) << MAX_BITS_PER_CHARACTER));
constexpr size_t LIMB_BITS = 32;
constexpr size_t LIMB_BYTES = 4;
constexpr size_t BITS_PER_BYTE = 8;
constexpr size_t MAX_LIMBS =
    size_t(MAX_LENGTH) * MAX_BITS_PER_CHARACTER / LIMB_BITS + 2;
constexpr double LIMB_SCALE = 4294967296.0;
constexpr size_t LOG2_LEADING_LIMBS = 3;
const char *const INTERNAL_ERROR = "Random Characters: internal counting error.";

class BigUnsigned {
public:
  BigUnsigned() = default;
  explicit BigUnsigned(uint32_t value) {
    m_limbs[0] = value;
    m_size = value != 0 ? 1 : 0;
  }
  BigUnsigned(const BigUnsigned &) = default;
  BigUnsigned &operator=(const BigUnsigned &) = default;
  ~BigUnsigned() {
    SecureZeroMemory(m_limbs.data(), sizeof(m_limbs));
    m_size = 0;
  }

  static BigUnsigned FromUint64(uint64_t value) {
    BigUnsigned result;
    result.m_limbs[0] = static_cast<uint32_t>(value);
    result.m_limbs[1] = static_cast<uint32_t>(value >> LIMB_BITS);
    result.m_size = 2;
    result.Normalize();
    return result;
  }

  static BigUnsigned FromBigEndianBytes(const uint8_t *bytes, size_t count,
                                        uint8_t topByteMask) {
    if (count > MAX_LIMBS * LIMB_BYTES)
      throw std::overflow_error(INTERNAL_ERROR);
    BigUnsigned result;
    for (size_t i = 0; i < count; i++) {
      uint8_t byte = bytes[count - 1 - i];
      if (i == count - 1)
        byte &= topByteMask;
      result.m_limbs[i / LIMB_BYTES] |= static_cast<uint32_t>(byte)
                                        << (BITS_PER_BYTE * (i % LIMB_BYTES));
    }
    result.m_size = (count + LIMB_BYTES - 1) / LIMB_BYTES;
    result.Normalize();
    return result;
  }

  static int Compare(const BigUnsigned &a, const BigUnsigned &b) {
    if (a.m_size != b.m_size)
      return a.m_size < b.m_size ? -1 : 1;
    for (size_t i = a.m_size; i-- > 0;) {
      if (a.m_limbs[i] != b.m_limbs[i])
        return a.m_limbs[i] < b.m_limbs[i] ? -1 : 1;
    }
    return 0;
  }

  static BigUnsigned Product(const BigUnsigned &a, const BigUnsigned &b) {
    BigUnsigned result;
    if (a.IsZero() || b.IsZero())
      return result;
    std::array<uint32_t, 2 * MAX_LIMBS> wide{};
    for (size_t i = 0; i < a.m_size; i++) {
      uint64_t carry = 0;
      for (size_t j = 0; j < b.m_size; j++) {
        const uint64_t sum = static_cast<uint64_t>(a.m_limbs[i]) * b.m_limbs[j] +
                             wide[i + j] + carry;
        wide[i + j] = static_cast<uint32_t>(sum);
        carry = sum >> LIMB_BITS;
      }
      wide[i + b.m_size] = static_cast<uint32_t>(carry);
    }
    size_t size = a.m_size + b.m_size;
    while (size > 0 && wide[size - 1] == 0)
      size--;
    if (size > MAX_LIMBS) {
      SecureZeroMemory(wide.data(), sizeof(wide));
      throw std::overflow_error(INTERNAL_ERROR);
    }
    std::copy(wide.begin(), wide.begin() + size, result.m_limbs.begin());
    result.m_size = size;
    SecureZeroMemory(wide.data(), sizeof(wide));
    return result;
  }

  bool IsZero() const { return m_size == 0; }

  size_t BitLength() const {
    if (m_size == 0)
      return 0;
    size_t topBits = 0;
    for (uint32_t top = m_limbs[m_size - 1]; top != 0; top >>= 1)
      topBits++;
    return (m_size - 1) * LIMB_BITS + topBits;
  }

  bool ToUint64(uint64_t &value) const {
    if (m_size > 2)
      return false;
    value = static_cast<uint64_t>(m_limbs[0]) |
            (static_cast<uint64_t>(m_limbs[1]) << LIMB_BITS);
    return true;
  }

  double Log2() const {
    const size_t first = m_size > LOG2_LEADING_LIMBS ? m_size - LOG2_LEADING_LIMBS : 0;
    double leading = 0.0;
    for (size_t i = m_size; i-- > first;)
      leading = leading * LIMB_SCALE + m_limbs[i];
    return std::log2(leading) + static_cast<double>(first * LIMB_BITS);
  }

  void Add(const BigUnsigned &other) {
    const size_t size = std::max(m_size, other.m_size);
    uint64_t carry = 0;
    for (size_t i = 0; i < size; i++) {
      const uint64_t sum =
          static_cast<uint64_t>(m_limbs[i]) + other.m_limbs[i] + carry;
      m_limbs[i] = static_cast<uint32_t>(sum);
      carry = sum >> LIMB_BITS;
    }
    m_size = size;
    if (carry != 0)
      PushLimb(static_cast<uint32_t>(carry));
  }

  void Subtract(const BigUnsigned &other) {
    if (Compare(*this, other) < 0)
      throw std::logic_error(INTERNAL_ERROR);
    uint32_t borrow = 0;
    for (size_t i = 0; i < m_size; i++) {
      const uint64_t taken = static_cast<uint64_t>(other.m_limbs[i]) + borrow;
      const uint64_t current = m_limbs[i];
      borrow = current < taken ? 1 : 0;
      m_limbs[i] = static_cast<uint32_t>(current - taken);
    }
    Normalize();
  }

  void MultiplySmall(uint32_t factor) {
    uint64_t carry = 0;
    for (size_t i = 0; i < m_size; i++) {
      const uint64_t product = static_cast<uint64_t>(m_limbs[i]) * factor + carry;
      m_limbs[i] = static_cast<uint32_t>(product);
      carry = product >> LIMB_BITS;
    }
    if (carry != 0)
      PushLimb(static_cast<uint32_t>(carry));
    Normalize();
  }

  uint32_t DivideSmall(uint32_t divisor) {
    if (divisor == 0)
      throw std::logic_error(INTERNAL_ERROR);
    uint64_t remainder = 0;
    for (size_t i = m_size; i-- > 0;) {
      const uint64_t current = (remainder << LIMB_BITS) | m_limbs[i];
      m_limbs[i] = static_cast<uint32_t>(current / divisor);
      remainder = current % divisor;
    }
    Normalize();
    return static_cast<uint32_t>(remainder);
  }

  void DivideSmallExactly(uint32_t divisor) {
    if (DivideSmall(divisor) != 0)
      throw std::logic_error(INTERNAL_ERROR);
  }

private:
  void PushLimb(uint32_t limb) {
    if (m_size >= MAX_LIMBS)
      throw std::overflow_error(INTERNAL_ERROR);
    m_limbs[m_size++] = limb;
  }

  void Normalize() {
    while (m_size > 0 && m_limbs[m_size - 1] == 0)
      m_size--;
  }

  std::array<uint32_t, MAX_LIMBS> m_limbs{};
  size_t m_size = 0;
};

struct CharacterGroup {
  std::vector<uint8_t> characterIndices;
  int minimum = 0;

  uint32_t Size() const { return static_cast<uint32_t>(characterIndices.size()); }
};

static bool IsPrintableWithoutSpace(char character) {
  const unsigned char code = static_cast<unsigned char>(character);
  return code > ' ' && code < 0x7F;
}

static bool AllPrintableWithoutSpace(const std::string &characters) {
  return std::all_of(characters.begin(), characters.end(), IsPrintableWithoutSpace);
}

static bool IsExcluded(const CharacterRules &rules, char character) {
  return (rules.excludeLookAlikes &&
          std::string_view(LOOK_ALIKE_CHARACTERS).find(character) !=
              std::string_view::npos) ||
         rules.excluded.find(character) != std::string::npos;
}

static std::string WithoutExcluded(const CharacterRules &rules,
                                   std::string_view characters) {
  std::string kept;
  std::copy_if(characters.begin(), characters.end(), std::back_inserter(kept),
               [&rules](char character) { return !IsExcluded(rules, character); });
  return kept;
}

static size_t CharacterSetSize(const CharacterRules &rules) {
  return CharacterPool(rules).size();
}

static void AdvanceBinomialTerm(BigUnsigned &term, int slots, int taken,
                                uint32_t setSize) {
  term.MultiplySmall(static_cast<uint32_t>(slots - taken));
  term.DivideSmallExactly(static_cast<uint32_t>(taken + 1));
  term.MultiplySmall(setSize);
}

static BigUnsigned LastGroupCount(const CharacterGroup &group, int slots) {
  BigUnsigned count;
  if (slots < group.minimum)
    return count;
  count = BigUnsigned(1);
  for (int i = 0; i < slots; i++)
    count.MultiplySmall(group.Size());
  return count;
}

}

using CharacterMinimumsInternal::BigUnsigned;
using CharacterMinimumsInternal::CharacterGroup;

struct CharacterMinimumsSampler::Tables {
  int length = 0;
  std::string characterSet;
  std::vector<CharacterGroup> groups;
  std::vector<std::vector<BigUnsigned>> completions;
  BigUnsigned total;
  size_t drawBytes = 0;
  uint8_t topByteMask = 0xFF;

  BigUnsigned CountFrom(size_t group, int slots) const {
    const CharacterGroup &current = groups[group];
    if (group + 1 == groups.size())
      return CharacterMinimumsInternal::LastGroupCount(current, slots);
    BigUnsigned sum;
    BigUnsigned term(1);
    for (int taken = 0; taken <= slots; taken++) {
      const BigUnsigned &rest = completions[group + 1][slots - taken];
      if (taken >= current.minimum && !rest.IsZero())
        sum.Add(BigUnsigned::Product(term, rest));
      if (taken < slots)
        CharacterMinimumsInternal::AdvanceBinomialTerm(term, slots, taken,
                                                       current.Size());
    }
    return sum;
  }

  std::vector<char> Decode(BigUnsigned &index,
                           std::vector<uint8_t> &binaryValue) const {
    const size_t slotCount = static_cast<size_t>(length);
    std::vector<char> password(slotCount, '\0');
    binaryValue.assign(slotCount, 0);
    std::vector<int> openSlots(slotCount);
    std::iota(openSlots.begin(), openSlots.end(), 0);
    std::vector<int> remainingSlots;
    std::vector<int> chosenSlots;
    std::vector<uint32_t> digits;
    remainingSlots.reserve(slotCount);
    chosenSlots.reserve(slotCount);
    digits.reserve(slotCount);
    const auto wipeWorkingState = [&]() {
      Crypto::SecureClearVector(openSlots);
      Crypto::SecureClearVector(remainingSlots);
      Crypto::SecureClearVector(chosenSlots);
      Crypto::SecureClearVector(digits);
    };

    try {
      int slotsLeft = length;
      for (size_t group = 0; group < groups.size(); group++) {
        const CharacterGroup &current = groups[group];
        const uint32_t setSize = current.Size();
        const bool lastGroup = group + 1 == groups.size();
        int count = slotsLeft;
        BigUnsigned bucket;
        if (lastGroup) {
          if (count < current.minimum)
            throw std::logic_error(CharacterMinimumsInternal::INTERNAL_ERROR);
        } else {
          count = -1;
          BigUnsigned term(1);
          for (int taken = 0; taken <= slotsLeft; taken++) {
            const BigUnsigned &rest = completions[group + 1][slotsLeft - taken];
            if (taken >= current.minimum && !rest.IsZero()) {
              bucket = BigUnsigned::Product(term, rest);
              if (BigUnsigned::Compare(index, bucket) < 0) {
                count = taken;
                break;
              }
              index.Subtract(bucket);
            }
            if (taken < slotsLeft)
              CharacterMinimumsInternal::AdvanceBinomialTerm(term, slotsLeft,
                                                             taken, setSize);
          }
          if (count < 0)
            throw std::logic_error(CharacterMinimumsInternal::INTERNAL_ERROR);
        }

        digits.clear();
        for (int i = 0; i < count; i++)
          digits.push_back(index.DivideSmall(setSize));

        chosenSlots.clear();
        remainingSlots.clear();
        if (lastGroup) {
          chosenSlots.insert(chosenSlots.end(), openSlots.begin(), openSlots.end());
        } else {
          BigUnsigned arrangements = bucket;
          for (int i = 0; i < count; i++)
            arrangements.DivideSmallExactly(setSize);
          int stillNeeded = count;
          int slotsUnseen = slotsLeft;
          for (int slot : openSlots) {
            if (stillNeeded == 0) {
              remainingSlots.push_back(slot);
              continue;
            }
            BigUnsigned withSlot = arrangements;
            withSlot.MultiplySmall(static_cast<uint32_t>(stillNeeded));
            withSlot.DivideSmallExactly(static_cast<uint32_t>(slotsUnseen));
            if (BigUnsigned::Compare(index, withSlot) < 0) {
              chosenSlots.push_back(slot);
              arrangements = withSlot;
              stillNeeded--;
            } else {
              index.Subtract(withSlot);
              arrangements.Subtract(withSlot);
              remainingSlots.push_back(slot);
            }
            slotsUnseen--;
          }
          if (stillNeeded != 0)
            throw std::logic_error(CharacterMinimumsInternal::INTERNAL_ERROR);
        }

        for (int i = 0; i < count; i++) {
          const uint8_t characterIndex = current.characterIndices[digits[i]];
          const size_t slot = static_cast<size_t>(chosenSlots[i]);
          password[slot] = characterSet[characterIndex];
          binaryValue[slot] = characterIndex;
        }
        openSlots.swap(remainingSlots);
        slotsLeft -= count;
      }
      if (slotsLeft != 0 || !index.IsZero())
        throw std::logic_error(CharacterMinimumsInternal::INTERNAL_ERROR);
    } catch (...) {
      wipeWorkingState();
      Crypto::SecureClearVector(password);
      Crypto::SecureClearVector(binaryValue);
      throw;
    }
    wipeWorkingState();
    return password;
  }
};

const char *CharacterCategoryCharacters(int category) {
  if (category < 0 || category >= CHARACTER_CATEGORY_COUNT)
    return "";
  return CharacterMinimumsInternal::CATEGORY_CHARACTERS[category];
}

const char *LookAlikeCharacters() {
  return CharacterMinimumsInternal::LOOK_ALIKE_CHARACTERS;
}

bool CharacterPoolIsCustomized(const CharacterRules &rules) {
  return rules.useCustomSet || rules.excludeLookAlikes || !rules.excluded.empty();
}

std::string CategoryCharacters(const CharacterRules &rules, int category) {
  if (category < 0 || category >= CHARACTER_CATEGORY_COUNT ||
      rules.useCustomSet || !rules.included[category])
    return "";
  return CharacterMinimumsInternal::WithoutExcluded(
      rules, CharacterMinimumsInternal::CATEGORY_CHARACTERS[category]);
}

std::string CharacterPool(const CharacterRules &rules) {
  if (rules.useCustomSet)
    return CharacterMinimumsInternal::WithoutExcluded(rules, rules.customSet);
  std::string pool;
  for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++)
    pool += CategoryCharacters(rules, category);
  return pool;
}

std::string CharacterPoolError(const CharacterRules &rules) {
  using CharacterMinimumsInternal::AllPrintableWithoutSpace;
  const std::string minimumPoolSize =
      std::to_string(AppConfig::RANDOM_CHARACTERS_MIN_POOL_SIZE);
  if (!AllPrintableWithoutSpace(rules.excluded))
    return "Excluded characters can only be printable ASCII, without spaces.";
  if (rules.useCustomSet) {
    if (!AllPrintableWithoutSpace(rules.customSet))
      return "The custom set can only use printable ASCII characters, without "
             "spaces.";
    for (size_t i = 0; i < rules.customSet.size(); i++) {
      if (rules.customSet.find(rules.customSet[i]) < i)
        return std::string("The custom set has \"") + rules.customSet[i] +
               "\" more than once. Each character can appear only once.";
    }
    if (rules.customSet.size() < AppConfig::RANDOM_CHARACTERS_MIN_POOL_SIZE)
      return "The custom set needs at least " + minimumPoolSize +
             " different characters.";
  } else if (std::none_of(rules.included.begin(), rules.included.end(),
                          [](bool included) { return included; })) {
    return "Select at least one character set (0-9, A-Z, a-z or Special).";
  }
  if (CharacterPool(rules).size() < AppConfig::RANDOM_CHARACTERS_MIN_POOL_SIZE)
    return "Fewer than " + minimumPoolSize +
           " characters are left after the exclusions.";
  return "";
}

CharacterRules CharacterRulesOf(const OutputSettings &settings) {
  CharacterRules rules;
  rules.length = settings.randomCharactersLength;
  rules.included = {settings.includeNumbers, settings.includeUppercase,
                    settings.includeLowercase, settings.includeSpecial};
  rules.minimums = settings.randomCharactersMinimums;
  rules.useCustomSet = settings.randomCharactersUseCustomSet;
  const std::vector<char> &customSet = settings.randomCharactersCustomSet;
  rules.customSet.assign(customSet.data(), strnlen(customSet.data(), customSet.size()));
  rules.excludeLookAlikes = settings.randomCharactersExcludeLookAlikes;
  const std::vector<char> &excluded = settings.randomCharactersExcluded;
  rules.excluded.assign(excluded.data(), strnlen(excluded.data(), excluded.size()));
  return rules;
}

bool CharacterMinimumsApplyToLength(int length) {
  return length <= CharacterMinimumsInternal::MAX_LENGTH;
}

int EffectiveMinimum(const CharacterRules &rules, int category) {
  if (category < 0 || category >= CHARACTER_CATEGORY_COUNT || rules.useCustomSet ||
      !rules.included[category] || !CharacterMinimumsApplyToLength(rules.length))
    return 0;
  return rules.minimums[category];
}

bool HasCharacterMinimums(const CharacterRules &rules) {
  for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
    if (EffectiveMinimum(rules, category) != 0)
      return true;
  }
  return false;
}

std::string CharacterRulesError(const CharacterRules &rules) {
  const std::string poolError = CharacterPoolError(rules);
  if (!poolError.empty())
    return poolError;
  if (!HasCharacterMinimums(rules))
    return "";
  long long minimumTotal = 0;
  for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
    const int minimum = EffectiveMinimum(rules, category);
    if (minimum < 0)
      return "Minimum counts cannot be negative.";
    if (minimum > 0 && CategoryCharacters(rules, category).empty())
      return std::string("Every ") +
             CharacterMinimumsInternal::CATEGORY_NAMES[category] +
             " character is excluded, so its minimum can't be met.";
    minimumTotal += minimum;
  }
  if (rules.length < 1)
    return "The length must be at least 1.";
  if (minimumTotal > rules.length)
    return "The minimum counts add up to more than the length.";
  return "";
}

double UnrestrictedCharacterBits(const CharacterRules &rules) {
  const size_t setSize = CharacterMinimumsInternal::CharacterSetSize(rules);
  if (setSize == 0 || rules.length < 1)
    return 0.0;
  return rules.length * std::log2(static_cast<double>(setSize));
}

size_t CharacterMinimumsBytesPerItem(const CharacterRules &rules) {
  if (!HasCharacterMinimums(rules) || !CharacterRulesError(rules).empty())
    return 0;
  const uint32_t setSize =
      static_cast<uint32_t>(CharacterMinimumsInternal::CharacterSetSize(rules));
  BigUnsigned unrestrictedCount(1);
  for (int i = 0; i < rules.length; i++)
    unrestrictedCount.MultiplySmall(setSize);
  const size_t bytesPerDraw =
      (unrestrictedCount.BitLength() + CharacterMinimumsInternal::BITS_PER_BYTE - 1) /
      CharacterMinimumsInternal::BITS_PER_BYTE;
  return AppConfig::RANDOM_CHARACTERS_MINIMUM_DRAWS_PER_ITEM * bytesPerDraw;
}

CharacterMinimumsSampler::CharacterMinimumsSampler(const CharacterRules &rules) {
  const std::string error = CharacterRulesError(rules);
  if (!error.empty())
    throw std::invalid_argument(error);
  if (rules.length < 1 || rules.length > CharacterMinimumsInternal::MAX_LENGTH)
    throw std::invalid_argument("Random Characters: unsupported length.");
  if (rules.useCustomSet)
    throw std::invalid_argument("Random Characters: minimums need the standard sets.");

  auto tables = std::make_unique<Tables>();
  tables->length = rules.length;
  CharacterGroup unrestricted;
  for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
    if (!rules.included[category])
      continue;
    const int minimum = EffectiveMinimum(rules, category);
    CharacterGroup restricted;
    restricted.minimum = minimum;
    CharacterGroup &target = minimum > 0 ? restricted : unrestricted;
    for (char character : CategoryCharacters(rules, category)) {
      target.characterIndices.push_back(
          static_cast<uint8_t>(tables->characterSet.size()));
      tables->characterSet.push_back(character);
    }
    if (minimum > 0)
      tables->groups.push_back(std::move(restricted));
  }
  if (!unrestricted.characterIndices.empty())
    tables->groups.push_back(std::move(unrestricted));

  const size_t groupCount = tables->groups.size();
  tables->completions.resize(groupCount);
  for (size_t group = groupCount; group-- > 1;) {
    tables->completions[group].resize(static_cast<size_t>(rules.length) + 1);
    for (int slots = 0; slots <= rules.length; slots++)
      tables->completions[group][static_cast<size_t>(slots)] =
          tables->CountFrom(group, slots);
  }
  tables->total = tables->CountFrom(0, rules.length);
  if (tables->total.IsZero())
    throw std::logic_error(CharacterMinimumsInternal::INTERNAL_ERROR);

  const size_t drawBits = tables->total.BitLength();
  tables->drawBytes = (drawBits + CharacterMinimumsInternal::BITS_PER_BYTE - 1) /
                      CharacterMinimumsInternal::BITS_PER_BYTE;
  const size_t topBits = drawBits % CharacterMinimumsInternal::BITS_PER_BYTE;
  tables->topByteMask =
      topBits == 0 ? 0xFF : static_cast<uint8_t>((1u << topBits) - 1);
  m_tables = std::move(tables);
}

CharacterMinimumsSampler::~CharacterMinimumsSampler() = default;
CharacterMinimumsSampler::CharacterMinimumsSampler(
    CharacterMinimumsSampler &&) noexcept = default;
CharacterMinimumsSampler &
CharacterMinimumsSampler::operator=(CharacterMinimumsSampler &&) noexcept = default;

double CharacterMinimumsSampler::Bits() const { return m_tables->total.Log2(); }

bool CharacterMinimumsSampler::CountAsUint64(uint64_t &count) const {
  return m_tables->total.ToUint64(count);
}

std::vector<char>
CharacterMinimumsSampler::Generate(const std::vector<uint8_t> &randomBytes,
                                   bool &allDrawsRejected,
                                   std::vector<uint8_t> &binaryValue) const {
  binaryValue.clear();
  allDrawsRejected = false;
  const Tables &tables = *m_tables;
  for (size_t offset = 0; tables.drawBytes <= randomBytes.size() - offset;
       offset += tables.drawBytes) {
    BigUnsigned candidate = BigUnsigned::FromBigEndianBytes(
        randomBytes.data() + offset, tables.drawBytes, tables.topByteMask);
    if (BigUnsigned::Compare(candidate, tables.total) < 0)
      return tables.Decode(candidate, binaryValue);
  }
  allDrawsRejected = true;
  return {};
}

std::vector<char>
CharacterMinimumsSampler::PasswordAtIndex(uint64_t index,
                                          std::vector<uint8_t> &binaryValue) const {
  binaryValue.clear();
  BigUnsigned position = BigUnsigned::FromUint64(index);
  if (BigUnsigned::Compare(position, m_tables->total) >= 0)
    throw std::out_of_range("Random Characters: index is past the last password.");
  return m_tables->Decode(position, binaryValue);
}

}
