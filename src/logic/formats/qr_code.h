#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include "../../crypto/secure_mem.h"

namespace QrCode {

enum ErrorCorrection {
  ERROR_CORRECTION_LOW = 0,
  ERROR_CORRECTION_MEDIUM = 1,
  ERROR_CORRECTION_QUARTILE = 2,
  ERROR_CORRECTION_HIGH = 3,
  ERROR_CORRECTION_COUNT = 4
};

inline constexpr int MIN_VERSION = 1;
inline constexpr int MAX_VERSION = 40;
inline constexpr int MASK_COUNT = 8;
inline constexpr int QUIET_ZONE_MODULES = 4;

struct Symbol {
  int version = 0;
  int size = 0;
  int errorCorrection = ERROR_CORRECTION_LOW;
  int mask = 0;
  Crypto::SecureBytes modules;

  bool IsDark(int x, int y) const {
    return modules[static_cast<size_t>(y) * size + x] != 0;
  }
};

bool Encode(const uint8_t *data, size_t length, Symbol &symbol);

size_t ByteCapacity(int version, int errorCorrection);
size_t MaxByteCapacity();
const char *ErrorCorrectionName(int errorCorrection);

int SizeOfVersion(int version);
int RawCodewords(int version);
int DataCodewords(int version, int errorCorrection);
int BlockCount(int version, int errorCorrection);
int ErrorCorrectionCodewordsPerBlock(int version, int errorCorrection);
int CharacterCountBits(int version);
std::vector<int> AlignmentPatternPositions(int version);
uint32_t FormatBits(int errorCorrection, int mask);
uint32_t VersionBits(int version);
std::vector<bool> FunctionModules(int version);
bool MaskInverts(int mask, int x, int y);

}
