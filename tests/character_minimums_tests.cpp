#include "test_framework.h"
#include "test_data.h"
#include "../config/AppConfig.h"
#include "../src/core/output_format.h"
#include "../src/logic/formats/character_minimums.h"
#include <array>
#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

using Tests::TextOf;

namespace {

constexpr double CHI_SQUARE_SIGMAS = 10.0;
constexpr double BITS_TOLERANCE = 1e-6;
constexpr bool TICKED = true;
constexpr bool UNTICKED = false;

CSPRNG::CharacterRules Rules(int length, std::array<bool, CHARACTER_CATEGORY_COUNT> included,
                             std::array<int, CHARACTER_CATEGORY_COUNT> minimums) {
    CSPRNG::CharacterRules rules;
    rules.length = length;
    rules.included = included;
    rules.minimums = minimums;
    return rules;
}

std::string CharacterSetOf(const CSPRNG::CharacterRules& rules) {
    std::string characterSet;
    for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
        if (rules.included[category])
            characterSet += CSPRNG::CharacterCategoryCharacters(category);
    }
    return characterSet;
}

int CategoryOf(char character) {
    for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
        if (character != '\0' && strchr(CSPRNG::CharacterCategoryCharacters(category), character))
            return category;
    }
    return -1;
}

bool MeetsRules(const std::string& text, const CSPRNG::CharacterRules& rules) {
    if (text.size() != static_cast<size_t>(rules.length))
        return false;
    std::array<int, CHARACTER_CATEGORY_COUNT> counts{};
    for (char character : text) {
        const int category = CategoryOf(character);
        if (category < 0 || !rules.included[category])
            return false;
        counts[category]++;
    }
    for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
        if (counts[category] < CSPRNG::EffectiveMinimum(rules, category))
            return false;
    }
    return true;
}

bool BinaryMatchesText(const std::vector<uint8_t>& binaryValue, const std::string& text,
                       const std::string& characterSet) {
    if (binaryValue.size() != text.size())
        return false;
    for (size_t i = 0; i < text.size(); i++) {
        if (binaryValue[i] >= characterSet.size() || characterSet[binaryValue[i]] != text[i])
            return false;
    }
    return true;
}

uint64_t BruteForceCount(const CSPRNG::CharacterRules& rules) {
    const std::string characterSet = CharacterSetOf(rules);
    uint64_t total = 1;
    for (int i = 0; i < rules.length; i++)
        total *= characterSet.size();
    uint64_t valid = 0;
    std::string text(static_cast<size_t>(rules.length), '\0');
    for (uint64_t index = 0; index < total; index++) {
        uint64_t remaining = index;
        for (char& character : text) {
            character = characterSet[remaining % characterSet.size()];
            remaining /= characterSet.size();
        }
        if (MeetsRules(text, rules))
            valid++;
    }
    return valid;
}

uint64_t CountOf(const CSPRNG::CharacterMinimumsSampler& sampler) {
    uint64_t count = 0;
    CHECK(sampler.CountAsUint64(count));
    return count;
}

void CheckEveryIndexGivesADistinctValidPassword(const CSPRNG::CharacterRules& rules,
                                                uint64_t expectedCount) {
    const CSPRNG::CharacterMinimumsSampler sampler(rules);
    const uint64_t count = CountOf(sampler);
    CHECK_EQ(count, expectedCount);
    const std::string characterSet = CharacterSetOf(rules);
    std::set<std::string> seen;
    size_t invalid = 0;
    std::vector<uint8_t> binaryValue;
    for (uint64_t index = 0; index < count; index++) {
        const std::string text = TextOf(sampler.PasswordAtIndex(index, binaryValue));
        if (!MeetsRules(text, rules) || !BinaryMatchesText(binaryValue, text, characterSet))
            invalid++;
        seen.insert(text);
    }
    CHECK_EQ(invalid, size_t(0));
    CHECK_EQ(seen.size(), static_cast<size_t>(count));
    CHECK_THROWS(sampler.PasswordAtIndex(count, binaryValue));
}

double InclusionExclusionBits(const CSPRNG::CharacterRules& rules) {
    const double setSize = static_cast<double>(CharacterSetOf(rules).size());
    std::vector<double> trackedSizes;
    for (int category = 0; category < CHARACTER_CATEGORY_COUNT; category++) {
        if (CSPRNG::EffectiveMinimum(rules, category) == 1)
            trackedSizes.push_back(
                static_cast<double>(strlen(CSPRNG::CharacterCategoryCharacters(category))));
    }
    long double share = 0.0L;
    for (size_t subset = 0; subset < (size_t(1) << trackedSizes.size()); subset++) {
        double excluded = 0.0;
        int sign = 1;
        for (size_t i = 0; i < trackedSizes.size(); i++) {
            if (subset & (size_t(1) << i)) {
                excluded += trackedSizes[i];
                sign = -sign;
            }
        }
        share += sign * std::pow(static_cast<long double>((setSize - excluded) / setSize),
                                 static_cast<long double>(rules.length));
    }
    return rules.length * std::log2(setSize) + static_cast<double>(std::log2(share));
}

std::string GenerateWithRetries(const CSPRNG::CharacterMinimumsSampler& sampler,
                                const CSPRNG::CharacterRules& rules, Tests::SplitMix64& random,
                                std::vector<uint8_t>& binaryValue) {
    bool allDrawsRejected = true;
    std::string text;
    while (allDrawsRejected) {
        std::vector<uint8_t> bytes(CSPRNG::CharacterMinimumsBytesPerItem(rules));
        for (uint8_t& byte : bytes)
            byte = static_cast<uint8_t>(random.Next() >> 56);
        text = TextOf(sampler.Generate(bytes, allDrawsRejected, binaryValue));
    }
    return text;
}

}

TEST(CharacterMinimumCountsMatchBruteForce) {
    const std::vector<CSPRNG::CharacterRules> cases = {
        Rules(3, {TICKED, UNTICKED, UNTICKED, TICKED}, {1, 0, 0, 1}),
        Rules(3, {TICKED, TICKED, UNTICKED, TICKED}, {0, 2, 0, 1}),
        Rules(2, {TICKED, TICKED, TICKED, TICKED}, {1, 0, 0, 1}),
        Rules(4, {TICKED, UNTICKED, UNTICKED, UNTICKED}, {2, 0, 0, 0}),
        Rules(3, {TICKED, UNTICKED, TICKED, TICKED}, {1, 0, 0, 1}),
        Rules(4, {UNTICKED, TICKED, TICKED, UNTICKED}, {0, 1, 1, 0}),
        Rules(3, {TICKED, TICKED, TICKED, TICKED}, {1, 1, 0, 1}),
        Rules(3, {TICKED, UNTICKED, UNTICKED, TICKED}, {3, 0, 0, 0}),
    };
    for (const CSPRNG::CharacterRules& rules : cases)
        CHECK_EQ(CountOf(CSPRNG::CharacterMinimumsSampler(rules)), BruteForceCount(rules));
}

TEST(CharacterMinimumIndicesGiveEveryValidPasswordOnce) {
    CheckEveryIndexGivesADistinctValidPassword(Rules(3, {TICKED, UNTICKED, UNTICKED, TICKED}, {1, 0, 0, 1}), 40320);
    CheckEveryIndexGivesADistinctValidPassword(Rules(3, {TICKED, TICKED, UNTICKED, TICKED}, {0, 2, 0, 1}), 64896);
    CheckEveryIndexGivesADistinctValidPassword(Rules(2, {TICKED, TICKED, TICKED, TICKED}, {1, 0, 0, 1}), 640);
    CheckEveryIndexGivesADistinctValidPassword(Rules(4, {TICKED, UNTICKED, UNTICKED, UNTICKED}, {2, 0, 0, 0}), 10000);
    CheckEveryIndexGivesADistinctValidPassword(Rules(3, {TICKED, UNTICKED, TICKED, TICKED}, {1, 0, 0, 1}), 90240);
    CheckEveryIndexGivesADistinctValidPassword(Rules(3, {TICKED, UNTICKED, UNTICKED, TICKED}, {2, 0, 0, 0}), 10600);
}

TEST(CharacterMinimumBitsMatchClosedForms) {
    const CSPRNG::CharacterRules noMinimums = Rules(16, {TICKED, TICKED, TICKED, TICKED}, {0, 0, 0, 0});
    CHECK(std::fabs(CSPRNG::CharacterMinimumsSampler(noMinimums).Bits() -
                    16 * std::log2(94.0)) < BITS_TOLERANCE);

    const CSPRNG::CharacterRules oneOfEach = Rules(16, {TICKED, TICKED, TICKED, TICKED}, {1, 1, 1, 1});
    CHECK(std::fabs(CSPRNG::CharacterMinimumsSampler(oneOfEach).Bits() -
                    InclusionExclusionBits(oneOfEach)) < BITS_TOLERANCE);

    const CSPRNG::CharacterRules longOneOfTwo = Rules(256, {TICKED, TICKED, TICKED, TICKED}, {1, 0, 0, 1});
    CHECK(std::fabs(CSPRNG::CharacterMinimumsSampler(longOneOfTwo).Bits() -
                    InclusionExclusionBits(longOneOfTwo)) < BITS_TOLERANCE);

    const CSPRNG::CharacterRules allDigits = Rules(16, {TICKED, TICKED, TICKED, TICKED}, {16, 0, 0, 0});
    CHECK_EQ(CountOf(CSPRNG::CharacterMinimumsSampler(allDigits)), uint64_t(10000000000000000));

    const CSPRNG::CharacterRules fullySplit = Rules(256, {TICKED, TICKED, TICKED, TICKED}, {64, 64, 64, 64});
    const double expectedBits =
        (std::lgamma(257.0) - 4.0 * std::lgamma(65.0)) / std::log(2.0) +
        64.0 * (std::log2(10.0) + 2.0 * std::log2(26.0) + std::log2(32.0));
    CHECK(std::fabs(CSPRNG::CharacterMinimumsSampler(fullySplit).Bits() - expectedBits) <
          BITS_TOLERANCE);

    const CSPRNG::CharacterRules longestSplit =
        Rules(512, {TICKED, TICKED, TICKED, TICKED}, {128, 128, 128, 128});
    const double longestExpectedBits =
        (std::lgamma(513.0) - 4.0 * std::lgamma(129.0)) / std::log(2.0) +
        128.0 * (std::log2(10.0) + 2.0 * std::log2(26.0) + std::log2(32.0));
    CHECK(std::fabs(CSPRNG::CharacterMinimumsSampler(longestSplit).Bits() -
                    longestExpectedBits) < BITS_TOLERANCE);

    const CSPRNG::CharacterRules longestOneOfTwo =
        Rules(512, {TICKED, TICKED, TICKED, TICKED}, {1, 0, 0, 1});
    CHECK(std::fabs(CSPRNG::CharacterMinimumsSampler(longestOneOfTwo).Bits() -
                    InclusionExclusionBits(longestOneOfTwo)) < BITS_TOLERANCE);
}

TEST(CharacterMinimumsAreAlwaysMet) {
    const std::vector<CSPRNG::CharacterRules> cases = {
        Rules(12, {TICKED, TICKED, TICKED, TICKED}, {2, 2, 2, 2}),
        Rules(16, {TICKED, TICKED, TICKED, TICKED}, {0, 0, 0, 15}),
        Rules(20, {TICKED, UNTICKED, TICKED, UNTICKED}, {5, 0, 0, 0}),
        Rules(256, {TICKED, TICKED, TICKED, TICKED}, {64, 64, 64, 64}),
        Rules(256, {TICKED, TICKED, TICKED, TICKED}, {1, 1, 1, 1}),
        Rules(512, {TICKED, TICKED, TICKED, TICKED}, {128, 128, 128, 128}),
        Rules(512, {TICKED, TICKED, TICKED, TICKED}, {0, 0, 0, 500}),
        Rules(1, {TICKED, TICKED, TICKED, TICKED}, {0, 0, 0, 1}),
    };
    Tests::SplitMix64 random(201);
    std::vector<uint8_t> binaryValue;
    for (const CSPRNG::CharacterRules& rules : cases) {
        const CSPRNG::CharacterMinimumsSampler sampler(rules);
        const std::string characterSet = CharacterSetOf(rules);
        size_t failures = 0;
        for (int item = 0; item < 200; item++) {
            const std::string text = GenerateWithRetries(sampler, rules, random, binaryValue);
            if (!MeetsRules(text, rules) || !BinaryMatchesText(binaryValue, text, characterSet))
                failures++;
        }
        CHECK_EQ(failures, size_t(0));
    }
}

TEST(CharacterMinimumPasswordsAreUniform) {
    const std::vector<CSPRNG::CharacterRules> cases = {
        Rules(2, {TICKED, TICKED, TICKED, TICKED}, {1, 0, 0, 1}),
        Rules(3, {TICKED, UNTICKED, UNTICKED, TICKED}, {2, 0, 0, 0}),
    };
    const size_t SAMPLES_PER_PASSWORD = 40;
    Tests::SplitMix64 random(202);
    std::vector<uint8_t> binaryValue;
    for (const CSPRNG::CharacterRules& rules : cases) {
        const CSPRNG::CharacterMinimumsSampler sampler(rules);
        const uint64_t count = CountOf(sampler);
        std::unordered_map<std::string, size_t> indexOf;
        for (uint64_t index = 0; index < count; index++)
            indexOf[TextOf(sampler.PasswordAtIndex(index, binaryValue))] = index;

        std::vector<size_t> counts(count, 0);
        size_t unknown = 0;
        for (size_t sample = 0; sample < count * SAMPLES_PER_PASSWORD; sample++) {
            const auto found = indexOf.find(GenerateWithRetries(sampler, rules, random, binaryValue));
            if (found == indexOf.end())
                unknown++;
            else
                counts[found->second]++;
        }
        CHECK_EQ(unknown, size_t(0));
        double chiSquare = 0.0;
        for (size_t observed : counts) {
            const double difference =
                static_cast<double>(observed) - static_cast<double>(SAMPLES_PER_PASSWORD);
            chiSquare += difference * difference / static_cast<double>(SAMPLES_PER_PASSWORD);
        }
        const double degreesOfFreedom = static_cast<double>(count) - 1.0;
        CHECK(chiSquare <= degreesOfFreedom + CHI_SQUARE_SIGMAS * std::sqrt(2.0 * degreesOfFreedom));
    }
}

TEST(CharacterMinimumsRejectOutOfRangeDraws) {
    const CSPRNG::CharacterRules rules = Rules(8, {TICKED, TICKED, TICKED, TICKED}, {1, 1, 1, 1});
    const CSPRNG::CharacterMinimumsSampler sampler(rules);
    std::vector<uint8_t> binaryValue;
    bool allDrawsRejected = false;
    CHECK(sampler.Generate(std::vector<uint8_t>(256, 0xFF), allDrawsRejected, binaryValue).empty());
    CHECK(allDrawsRejected);
    CHECK(binaryValue.empty());
    CHECK(sampler.Generate({}, allDrawsRejected, binaryValue).empty());
    CHECK(allDrawsRejected);

    const std::string first =
        TextOf(sampler.Generate(std::vector<uint8_t>(256, 0x00), allDrawsRejected, binaryValue));
    CHECK(!allDrawsRejected);
    CHECK_EQ(first, TextOf(sampler.PasswordAtIndex(0, binaryValue)));
}

TEST(CharacterMinimumRulesAreChecked) {
    const int MAX_LENGTH = AppConfig::RANDOM_CHARACTERS_MAX_LENGTH_WITH_MINIMUMS;
    const CSPRNG::CharacterRules overLength =
        Rules(4, {TICKED, TICKED, TICKED, TICKED}, {2, 2, 1, 0});
    CHECK(!CSPRNG::CharacterRulesError(overLength).empty());
    CHECK_THROWS(const CSPRNG::CharacterMinimumsSampler sampler(overLength));
    CHECK(CSPRNG::CharacterRulesError(Rules(4, {TICKED, TICKED, TICKED, TICKED}, {1, 1, 1, 1})).empty());
    CHECK(CSPRNG::CharacterMinimumsApplyToLength(MAX_LENGTH));
    CHECK(!CSPRNG::CharacterMinimumsApplyToLength(MAX_LENGTH + 1));
    CHECK(CSPRNG::HasCharacterMinimums(
        Rules(MAX_LENGTH, {TICKED, TICKED, TICKED, TICKED}, {1, 0, 0, 0})));
    const CSPRNG::CharacterRules pastLimit =
        Rules(MAX_LENGTH + 1, {TICKED, TICKED, TICKED, TICKED}, {1, 0, 0, 0});
    CHECK(!CSPRNG::HasCharacterMinimums(pastLimit));
    CHECK_EQ(CSPRNG::EffectiveMinimum(pastLimit, CHARACTER_NUMBERS), 0);
    CHECK(CSPRNG::CharacterRulesError(pastLimit).empty());
    CHECK(!CSPRNG::CharacterRulesError(Rules(4, {UNTICKED, UNTICKED, UNTICKED, UNTICKED}, {0, 0, 0, 0})).empty());
    CHECK(!CSPRNG::CharacterRulesError(Rules(4, {TICKED, TICKED, TICKED, TICKED}, {-1, 0, 0, 0})).empty());

    const CSPRNG::CharacterRules excludedMinimum = Rules(4, {TICKED, UNTICKED, UNTICKED, UNTICKED}, {0, 9, 0, 0});
    CHECK(!CSPRNG::HasCharacterMinimums(excludedMinimum));
    CHECK_EQ(CSPRNG::EffectiveMinimum(excludedMinimum, CHARACTER_UPPERCASE), 0);
    CHECK(CSPRNG::CharacterRulesError(excludedMinimum).empty());

    CHECK_EQ(CSPRNG::CharacterMinimumsBytesPerItem(Rules(16, {TICKED, TICKED, TICKED, TICKED}, {1, 0, 0, 0})),
             AppConfig::RANDOM_CHARACTERS_MINIMUM_DRAWS_PER_ITEM * 14);
    CHECK_EQ(CSPRNG::CharacterMinimumsBytesPerItem(Rules(4, {TICKED, TICKED, TICKED, TICKED}, {2, 2, 1, 0})),
             size_t(0));
}

TEST(CharacterPoolAppliesExclusionsAndCustomSets) {
    CSPRNG::CharacterRules rules = Rules(8, {TICKED, TICKED, TICKED, TICKED}, {0, 0, 0, 0});
    CHECK(!CSPRNG::CharacterPoolIsCustomized(rules));
    CHECK_EQ(CSPRNG::CharacterPool(rules), CharacterSetOf(rules));
    CHECK_EQ(std::string(CSPRNG::LookAlikeCharacters()), std::string("0Oo1lI5S"));

    rules.excludeLookAlikes = true;
    CHECK(CSPRNG::CharacterPoolIsCustomized(rules));
    CHECK_EQ(CSPRNG::CharacterPool(rules).size(), size_t(94 - 8));
    CHECK(CSPRNG::CharacterPool(rules).find_first_of("0Oo1lI5S") == std::string::npos);
    CHECK_EQ(CSPRNG::CategoryCharacters(rules, CHARACTER_NUMBERS), std::string("2346789"));
    rules.excluded = "aeiouAEIOU";
    CHECK_EQ(CSPRNG::CategoryCharacters(rules, CHARACTER_LOWERCASE),
             std::string("bcdfghjkmnpqrstvwxyz"));
    CHECK(CSPRNG::CharacterRulesError(rules).empty());

    CSPRNG::CharacterRules custom = Rules(8, {TICKED, TICKED, TICKED, TICKED}, {1, 1, 1, 1});
    custom.useCustomSet = true;
    custom.customSet = "abc";
    CHECK_EQ(CSPRNG::CharacterPool(custom), std::string("abc"));
    CHECK_EQ(CSPRNG::CategoryCharacters(custom, CHARACTER_NUMBERS), std::string());
    CHECK(!CSPRNG::HasCharacterMinimums(custom));
    CHECK(CSPRNG::CharacterRulesError(custom).empty());
    CHECK(std::fabs(CSPRNG::UnrestrictedCharacterBits(custom) - 8.0 * std::log2(3.0)) <
          BITS_TOLERANCE);
    CHECK_THROWS(const CSPRNG::CharacterMinimumsSampler sampler(custom));
}

TEST(CharacterPoolErrors) {
    CSPRNG::CharacterRules digits = Rules(8, {TICKED, UNTICKED, UNTICKED, UNTICKED}, {0, 0, 0, 0});
    digits.excluded = "01234567";
    CHECK(CSPRNG::CharacterPoolError(digits).empty());
    digits.excluded = "012345678";
    CHECK(!CSPRNG::CharacterPoolError(digits).empty());
    digits.excluded = "0123456789";
    CHECK(!CSPRNG::CharacterPoolError(digits).empty());
    digits.excluded = "0 1";
    CHECK(!CSPRNG::CharacterPoolError(digits).empty());
    digits.excluded = "\xC3\xA9";
    CHECK(!CSPRNG::CharacterPoolError(digits).empty());

    CSPRNG::CharacterRules custom = Rules(8, {UNTICKED, UNTICKED, UNTICKED, UNTICKED}, {0, 0, 0, 0});
    custom.useCustomSet = true;
    custom.customSet = "ab";
    CHECK(CSPRNG::CharacterPoolError(custom).empty());
    custom.customSet = "aba";
    CHECK(!CSPRNG::CharacterPoolError(custom).empty());
    custom.customSet = "a";
    CHECK(!CSPRNG::CharacterPoolError(custom).empty());
    custom.customSet = "a\x7F";
    CHECK(!CSPRNG::CharacterPoolError(custom).empty());
    custom.customSet = "ab";
    custom.excluded = "a";
    CHECK(!CSPRNG::CharacterPoolError(custom).empty());

    CSPRNG::CharacterRules emptiedMinimum = Rules(8, {TICKED, TICKED, UNTICKED, UNTICKED}, {1, 0, 0, 0});
    emptiedMinimum.excluded = "0123456789";
    CHECK(CSPRNG::CharacterPoolError(emptiedMinimum).empty());
    CHECK(!CSPRNG::CharacterRulesError(emptiedMinimum).empty());
    CHECK_THROWS(const CSPRNG::CharacterMinimumsSampler sampler(emptiedMinimum));
}

TEST(CharacterMinimumsCountOnlyKeptCharacters) {
    CSPRNG::CharacterRules rules = Rules(4, {TICKED, TICKED, UNTICKED, UNTICKED}, {1, 1, 0, 0});
    rules.excludeLookAlikes = true;
    const CSPRNG::CharacterMinimumsSampler sampler(rules);
    const uint64_t kept = 7 + 23;
    const uint64_t expected = kept * kept * kept * kept - 23ull * 23 * 23 * 23 - 7ull * 7 * 7 * 7;
    uint64_t count = 0;
    CHECK(sampler.CountAsUint64(count));
    CHECK_EQ(count, expected);
    CHECK(std::fabs(sampler.Bits() - std::log2(static_cast<double>(expected))) < BITS_TOLERANCE);

    std::set<std::string> seen;
    std::vector<uint8_t> binaryValue;
    for (uint64_t index = 0; index < count; index += count / 997) {
        const std::string password = TextOf(sampler.PasswordAtIndex(index, binaryValue));
        CHECK(MeetsRules(password, rules));
        CHECK(password.find_first_of("0Oo1lI5S") == std::string::npos);
        seen.insert(password);
    }
    const std::string last = TextOf(sampler.PasswordAtIndex(count - 1, binaryValue));
    CHECK(MeetsRules(last, rules));
    CHECK(last.find_first_of("0Oo1lI5S") == std::string::npos);
    CHECK(seen.size() > 990);
}
