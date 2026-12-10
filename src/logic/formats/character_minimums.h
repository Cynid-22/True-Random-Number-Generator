#pragma once
#include "../../core/output_format.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct OutputSettings;

namespace CSPRNG {

struct CharacterRules {
  int length = 0;
  std::array<bool, CHARACTER_CATEGORY_COUNT> included{};
  std::array<int, CHARACTER_CATEGORY_COUNT> minimums{};
  bool useCustomSet = false;
  std::string customSet;
  bool excludeLookAlikes = false;
  std::string excluded;
};

const char *CharacterCategoryCharacters(int category);
const char *LookAlikeCharacters();
bool CharacterPoolIsCustomized(const CharacterRules &rules);
std::string CategoryCharacters(const CharacterRules &rules, int category);
std::string CharacterPool(const CharacterRules &rules);
std::string CharacterPoolError(const CharacterRules &rules);
CharacterRules CharacterRulesOf(const OutputSettings &settings);
bool CharacterMinimumsApplyToLength(int length);
int EffectiveMinimum(const CharacterRules &rules, int category);
bool HasCharacterMinimums(const CharacterRules &rules);
std::string CharacterRulesError(const CharacterRules &rules);
double UnrestrictedCharacterBits(const CharacterRules &rules);
size_t CharacterMinimumsBytesPerItem(const CharacterRules &rules);

class CharacterMinimumsSampler {
public:
  explicit CharacterMinimumsSampler(const CharacterRules &rules);
  ~CharacterMinimumsSampler();
  CharacterMinimumsSampler(CharacterMinimumsSampler &&) noexcept;
  CharacterMinimumsSampler &operator=(CharacterMinimumsSampler &&) noexcept;

  double Bits() const;
  bool CountAsUint64(uint64_t &count) const;
  std::vector<char> Generate(const std::vector<uint8_t> &randomBytes,
                             bool &allDrawsRejected,
                             std::vector<uint8_t> &binaryValue) const;
  std::vector<char> PasswordAtIndex(uint64_t index,
                                    std::vector<uint8_t> &binaryValue) const;

private:
  struct Tables;
  std::unique_ptr<Tables> m_tables;
};

}
