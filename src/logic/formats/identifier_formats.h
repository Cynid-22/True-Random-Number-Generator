#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "../../core/output_settings.h"
#include "uniform_draw.h"

namespace CSPRNG {

inline constexpr size_t ULID_TEXT_LENGTH = 26;
inline constexpr size_t ULID_BYTE_COUNT = 16;
inline constexpr size_t ULID_RANDOM_BYTE_COUNT = 10;
inline constexpr size_t ULID_INCREMENT_BYTE_COUNT = 6;
inline constexpr int ULID_RANDOM_BITS = 80;

inline constexpr size_t MAC_ADDRESS_BYTE_COUNT = 6;
inline constexpr int MAC_ADDRESS_RANDOM_BITS = 46;

const char *NanoIdAlphabetName(int alphabet);
std::string NanoIdAlphabetOf(const OutputSettings &settings);
int NanoIdLengthOf(const OutputSettings &settings);
std::string NanoIdAlphabetError(const std::string &alphabet);
std::string NanoIdError(const OutputSettings &settings);
double NanoIdBits(size_t alphabetSize, int length);
size_t NanoIdByteBudget(size_t alphabetSize, int length);
double IdsBeforeCollisionChanceLog2(double bitsPerId, double chance);

std::vector<char> GenerateNanoId(UniformDraws &draws, const std::string &alphabet,
                                 int length, std::vector<uint8_t> &binaryValue);

struct UlidOptions {
  int ordering = ULID_MONOTONIC_RANDOM;
  int incrementBits = 32;
  bool lowercase = false;
};

struct UlidState {
  uint64_t lastTimestampMs = 0;
  bool hasLastTimestamp = false;
  uint64_t randomHigh = 0;
  uint64_t randomLow = 0;
};

UlidOptions UlidOptionsOf(const OutputSettings &settings);
const char *UlidOrderingName(int ordering);
double UlidBits(int ordering);
uint64_t CurrentUnixMilliseconds();

std::vector<char> GenerateUlid(const std::vector<uint8_t> &randomBytes,
                               const UlidOptions &options, uint64_t nowMs,
                               UlidState &state, std::vector<uint8_t> &binaryValue);

const char *MacSeparatorName(int separator);

std::vector<char> GenerateMacAddress(const std::vector<uint8_t> &randomBytes,
                                     int separator, bool uppercase,
                                     std::vector<uint8_t> &binaryValue);

}
