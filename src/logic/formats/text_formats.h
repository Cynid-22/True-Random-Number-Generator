#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace CSPRNG {

std::vector<char> GenerateRandomCharacters(
    const std::vector<uint8_t> &randomBytes,
    int length,
    const std::string &characterSet,
    std::vector<uint8_t> &binaryValue);

const char *PassphraseCaseName(int letterCase);

double PassphraseNumberBits(int wordCount, int numberCount);

int FewestPassphraseNumbersForMostBits(int wordCount);

std::vector<char> GeneratePassphrase(
    const std::vector<uint8_t> &randomBytes,
    int wordCount,
    int numberCount,
    const std::string &separator,
    int letterCase,
    const std::vector<std::string> &wordList,
    std::vector<uint8_t> &binaryValue);

}
