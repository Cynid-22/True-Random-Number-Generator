#include "qr_code.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>

namespace QrCode {

namespace {

constexpr uint8_t ECC_CODEWORDS_PER_BLOCK[ERROR_CORRECTION_COUNT][MAX_VERSION + 1] = {
    {0,  7,  10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28,
     28, 28, 30, 30, 26, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30},
    {0,  10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26,
     26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28},
    {0,  13, 22, 18, 26, 18, 24, 18, 22, 20, 24, 28, 26, 24, 20, 30, 24, 28, 28, 26, 30,
     28, 30, 30, 30, 30, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30},
    {0,  17, 28, 22, 16, 22, 28, 26, 26, 24, 28, 24, 28, 22, 24, 24, 30, 28, 28, 26, 28,
     30, 24, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30},
};

constexpr uint8_t BLOCK_COUNTS[ERROR_CORRECTION_COUNT][MAX_VERSION + 1] = {
    {0,  1,  1,  1,  1,  1,  2,  2,  2,  2,  4,  4,  4,  4,  4,  6,  6,  6,  6,  7,  8,
     8,  9,  9,  10, 12, 12, 12, 13, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 24, 25},
    {0,  1,  1,  1,  2,  2,  4,  4,  4,  5,  5,  5,  8,  9,  9,  10, 10, 11, 13, 14, 16,
     17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49},
    {0,  1,  1,  2,  2,  4,  4,  6,  6,  8,  8,  8,  10, 12, 16, 12, 17, 16, 18, 21, 20,
     23, 23, 25, 27, 29, 34, 34, 35, 38, 40, 43, 45, 48, 51, 53, 56, 59, 62, 65, 68},
    {0,  1,  1,  2,  4,  4,  4,  5,  6,  8,  8,  11, 11, 16, 16, 18, 16, 19, 21, 25, 25,
     25, 34, 30, 32, 35, 37, 40, 42, 45, 48, 51, 54, 57, 60, 63, 66, 70, 74, 77, 81},
};

constexpr uint32_t FORMAT_LEVEL_BITS[ERROR_CORRECTION_COUNT] = {1, 0, 3, 2};
constexpr uint32_t FORMAT_GENERATOR = 0x537;
constexpr uint32_t FORMAT_XOR_MASK = 0x5412;
constexpr int FORMAT_CHECK_BITS = 10;
constexpr uint32_t VERSION_GENERATOR = 0x1F25;
constexpr int VERSION_DATA_BITS = 6;
constexpr int VERSION_CHECK_BITS = 12;
constexpr int VERSION_INFO_BITS = VERSION_DATA_BITS + VERSION_CHECK_BITS;
constexpr int FIRST_VERSION_WITH_VERSION_INFO = 7;

constexpr int GALOIS_FIELD_REDUCTION = 0x11D;
constexpr uint8_t GALOIS_FIELD_GENERATOR = 0x02;

constexpr uint32_t BYTE_MODE_INDICATOR = 0x4;
constexpr int MODE_INDICATOR_BITS = 4;
constexpr int SHORT_CHARACTER_COUNT_BITS = 8;
constexpr int LONG_CHARACTER_COUNT_BITS = 16;
constexpr int LAST_VERSION_WITH_SHORT_COUNT = 9;
constexpr int MAX_TERMINATOR_BITS = 4;
constexpr uint8_t PAD_BYTES[2] = {0xEC, 0x11};

constexpr int TIMING_COORDINATE = 6;
constexpr int FINDER_CENTER_OFFSET = 3;
constexpr int FINDER_REACH = 4;
constexpr int ALIGNMENT_REACH = 2;
constexpr int VERSION_SEVEN_STEP_DIVISOR = 7;
constexpr int VERSION_THIRTY_TWO = 32;
constexpr int VERSION_THIRTY_TWO_ALIGNMENT_STEP = 26;

constexpr long RUN_PENALTY = 3;
constexpr long BLOCK_PENALTY = 3;
constexpr long FINDER_LIKE_PENALTY = 40;
constexpr long BALANCE_PENALTY = 10;
constexpr int PENALTY_RUN_LENGTH = 5;

constexpr const char *ERROR_CORRECTION_NAMES[ERROR_CORRECTION_COUNT] = {
    "L (7%)", "M (15%)", "Q (25%)", "H (30%)"};

class Matrix {
public:
  explicit Matrix(int version)
      : m_size(SizeOfVersion(version)),
        m_dark(static_cast<size_t>(m_size) * m_size, 0),
        m_function(static_cast<size_t>(m_size) * m_size, false) {}

  int Size() const { return m_size; }
  bool IsDark(int x, int y) const { return m_dark[Index(x, y)] != 0; }
  bool IsFunction(int x, int y) const { return m_function[Index(x, y)]; }

  void SetFunction(int x, int y, bool dark) {
    m_dark[Index(x, y)] = dark ? 1 : 0;
    m_function[Index(x, y)] = true;
  }

  void SetData(int x, int y, bool dark) { m_dark[Index(x, y)] = dark ? 1 : 0; }
  void Flip(int x, int y) { m_dark[Index(x, y)] ^= 1; }

  const std::vector<bool> &FunctionMap() const { return m_function; }
  Crypto::SecureBytes TakeModules() { return std::move(m_dark); }

private:
  size_t Index(int x, int y) const {
    return static_cast<size_t>(y) * m_size + x;
  }

  int m_size;
  Crypto::SecureBytes m_dark;
  std::vector<bool> m_function;
};

bool BitOf(uint32_t value, int bit) { return ((value >> bit) & 1) != 0; }

void DrawFinder(Matrix &matrix, int centerX, int centerY) {
  for (int dy = -FINDER_REACH; dy <= FINDER_REACH; dy++) {
    for (int dx = -FINDER_REACH; dx <= FINDER_REACH; dx++) {
      const int x = centerX + dx;
      const int y = centerY + dy;
      if (x < 0 || x >= matrix.Size() || y < 0 || y >= matrix.Size())
        continue;
      const int ring = std::max(std::abs(dx), std::abs(dy));
      matrix.SetFunction(x, y, ring != 2 && ring != 4);
    }
  }
}

void DrawAlignment(Matrix &matrix, int centerX, int centerY) {
  for (int dy = -ALIGNMENT_REACH; dy <= ALIGNMENT_REACH; dy++)
    for (int dx = -ALIGNMENT_REACH; dx <= ALIGNMENT_REACH; dx++)
      matrix.SetFunction(centerX + dx, centerY + dy,
                         std::max(std::abs(dx), std::abs(dy)) != 1);
}

void DrawFormat(Matrix &matrix, int errorCorrection, int mask) {
  const uint32_t bits = FormatBits(errorCorrection, mask);
  const int size = matrix.Size();

  for (int i = 0; i <= 5; i++)
    matrix.SetFunction(8, i, BitOf(bits, i));
  matrix.SetFunction(8, 7, BitOf(bits, 6));
  matrix.SetFunction(8, 8, BitOf(bits, 7));
  matrix.SetFunction(7, 8, BitOf(bits, 8));
  for (int i = 9; i < 15; i++)
    matrix.SetFunction(14 - i, 8, BitOf(bits, i));

  for (int i = 0; i < 8; i++)
    matrix.SetFunction(size - 1 - i, 8, BitOf(bits, i));
  for (int i = 8; i < 15; i++)
    matrix.SetFunction(8, size - 15 + i, BitOf(bits, i));
  matrix.SetFunction(8, size - 8, true);
}

void DrawVersion(Matrix &matrix, int version) {
  if (version < FIRST_VERSION_WITH_VERSION_INFO)
    return;
  const uint32_t bits = VersionBits(version);
  const int size = matrix.Size();
  for (int i = 0; i < VERSION_INFO_BITS; i++) {
    const int along = size - 11 + i % 3;
    const int across = i / 3;
    matrix.SetFunction(along, across, BitOf(bits, i));
    matrix.SetFunction(across, along, BitOf(bits, i));
  }
}

void DrawFunctionPatterns(Matrix &matrix, int version) {
  const int size = matrix.Size();
  for (int i = 0; i < size; i++) {
    matrix.SetFunction(TIMING_COORDINATE, i, i % 2 == 0);
    matrix.SetFunction(i, TIMING_COORDINATE, i % 2 == 0);
  }

  const int farCenter = size - 1 - FINDER_CENTER_OFFSET;
  DrawFinder(matrix, FINDER_CENTER_OFFSET, FINDER_CENTER_OFFSET);
  DrawFinder(matrix, farCenter, FINDER_CENTER_OFFSET);
  DrawFinder(matrix, FINDER_CENTER_OFFSET, farCenter);

  const std::vector<int> positions = AlignmentPatternPositions(version);
  const size_t count = positions.size();
  for (size_t i = 0; i < count; i++) {
    for (size_t j = 0; j < count; j++) {
      const bool onFinder = (i == 0 && j == 0) || (i == 0 && j == count - 1) ||
                            (i == count - 1 && j == 0);
      if (!onFinder)
        DrawAlignment(matrix, positions[i], positions[j]);
    }
  }

  DrawFormat(matrix, ERROR_CORRECTION_MEDIUM, 0);
  DrawVersion(matrix, version);
}

uint8_t GaloisMultiply(uint8_t x, uint8_t y) {
  int product = 0;
  for (int bit = 7; bit >= 0; bit--) {
    product = (product << 1) ^ ((product >> 7) * GALOIS_FIELD_REDUCTION);
    product ^= ((y >> bit) & 1) * x;
  }
  return static_cast<uint8_t>(product);
}

std::vector<uint8_t> ReedSolomonGenerator(int degree) {
  std::vector<uint8_t> generator(static_cast<size_t>(degree), 0);
  generator.back() = 1;
  uint8_t root = 1;
  for (int i = 0; i < degree; i++) {
    for (size_t j = 0; j < generator.size(); j++) {
      generator[j] = GaloisMultiply(generator[j], root);
      if (j + 1 < generator.size())
        generator[j] ^= generator[j + 1];
    }
    root = GaloisMultiply(root, GALOIS_FIELD_GENERATOR);
  }
  return generator;
}

Crypto::SecureBytes ReedSolomonRemainder(const uint8_t *data, size_t length,
                                         const std::vector<uint8_t> &generator) {
  Crypto::SecureBytes remainder(generator.size(), 0);
  for (size_t i = 0; i < length; i++) {
    const uint8_t factor = data[i] ^ remainder.front();
    std::move(remainder.begin() + 1, remainder.end(), remainder.begin());
    remainder.back() = 0;
    for (size_t j = 0; j < remainder.size(); j++)
      remainder[j] ^= GaloisMultiply(generator[j], factor);
  }
  return remainder;
}

class BitWriter {
public:
  explicit BitWriter(Crypto::SecureBytes &bytes) : m_bytes(bytes) {}

  void Append(uint32_t value, int bitCount) {
    for (int bit = bitCount - 1; bit >= 0; bit--) {
      if (BitOf(value, bit))
        m_bytes[m_position >> 3] |= static_cast<uint8_t>(0x80 >> (m_position & 7));
      m_position++;
    }
  }

  void SkipZeros(size_t bitCount) { m_position += bitCount; }
  size_t Position() const { return m_position; }

private:
  Crypto::SecureBytes &m_bytes;
  size_t m_position = 0;
};

Crypto::SecureBytes BuildDataCodewords(const uint8_t *data, size_t length,
                                       int version, int errorCorrection) {
  const size_t capacity = static_cast<size_t>(DataCodewords(version, errorCorrection));
  Crypto::SecureBytes codewords(capacity, 0);
  BitWriter writer(codewords);
  writer.Append(BYTE_MODE_INDICATOR, MODE_INDICATOR_BITS);
  writer.Append(static_cast<uint32_t>(length), CharacterCountBits(version));
  for (size_t i = 0; i < length; i++)
    writer.Append(data[i], 8);

  const size_t capacityBits = capacity * 8;
  writer.SkipZeros(std::min<size_t>(MAX_TERMINATOR_BITS,
                                    capacityBits - writer.Position()));
  size_t padIndex = 0;
  for (size_t i = (writer.Position() + 7) / 8; i < capacity; i++) {
    codewords[i] = PAD_BYTES[padIndex];
    padIndex ^= 1;
  }
  return codewords;
}

Crypto::SecureBytes AddErrorCorrectionAndInterleave(
    const Crypto::SecureBytes &dataCodewords, int version, int errorCorrection) {
  const int blockCount = BlockCount(version, errorCorrection);
  const int eccLength = ErrorCorrectionCodewordsPerBlock(version, errorCorrection);
  const int rawCodewords = RawCodewords(version);
  const int shortBlockCount = blockCount - rawCodewords % blockCount;
  const int shortBlockLength = rawCodewords / blockCount;
  const int shortBlockDataLength = shortBlockLength - eccLength;
  const std::vector<uint8_t> generator = ReedSolomonGenerator(eccLength);

  std::vector<Crypto::SecureBytes> blocks;
  blocks.reserve(static_cast<size_t>(blockCount));
  size_t offset = 0;
  for (int i = 0; i < blockCount; i++) {
    const size_t dataLength =
        static_cast<size_t>(shortBlockDataLength + (i < shortBlockCount ? 0 : 1));
    Crypto::SecureBytes block;
    block.reserve(static_cast<size_t>(shortBlockLength) + 1);
    block.insert(block.end(), dataCodewords.begin() + offset,
                 dataCodewords.begin() + offset + dataLength);
    offset += dataLength;
    const Crypto::SecureBytes ecc =
        ReedSolomonRemainder(block.data(), block.size(), generator);
    if (i < shortBlockCount)
      block.push_back(0);
    block.insert(block.end(), ecc.begin(), ecc.end());
    blocks.push_back(std::move(block));
  }

  Crypto::SecureBytes interleaved;
  interleaved.reserve(static_cast<size_t>(rawCodewords));
  for (int i = 0; i <= shortBlockLength; i++)
    for (int j = 0; j < blockCount; j++)
      if (i != shortBlockDataLength || j >= shortBlockCount)
        interleaved.push_back(blocks[j][i]);
  return interleaved;
}

void DrawCodewords(Matrix &matrix, const Crypto::SecureBytes &codewords) {
  const int size = matrix.Size();
  const size_t bitCount = codewords.size() * 8;
  size_t bitIndex = 0;
  for (int right = size - 1; right >= 1; right -= 2) {
    if (right == TIMING_COORDINATE)
      right = TIMING_COORDINATE - 1;
    const bool upward = ((right + 1) & 2) == 0;
    for (int vertical = 0; vertical < size; vertical++) {
      for (int column = 0; column < 2; column++) {
        const int x = right - column;
        const int y = upward ? size - 1 - vertical : vertical;
        if (matrix.IsFunction(x, y) || bitIndex >= bitCount)
          continue;
        matrix.SetData(x, y, ((codewords[bitIndex >> 3] >> (7 - (bitIndex & 7))) & 1) != 0);
        bitIndex++;
      }
    }
  }
}

void ApplyMask(Matrix &matrix, int mask) {
  const int size = matrix.Size();
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      if (!matrix.IsFunction(x, y) && MaskInverts(mask, x, y))
        matrix.Flip(x, y);
}

using RunHistory = std::array<int, 7>;

void AddRunToHistory(int runLength, RunHistory &history, int size) {
  if (history[0] == 0)
    runLength += size;
  std::move_backward(history.begin(), history.end() - 1, history.end());
  history[0] = runLength;
}

int CountFinderLikePatterns(const RunHistory &history) {
  const int unit = history[1];
  const bool core = unit > 0 && history[2] == unit && history[3] == unit * 3 &&
                    history[4] == unit && history[5] == unit;
  return (core && history[0] >= unit * 4 && history[6] >= unit ? 1 : 0) +
         (core && history[6] >= unit * 4 && history[0] >= unit ? 1 : 0);
}

int FinishLineAndCountFinderLikePatterns(bool runDark, int runLength,
                                         RunHistory &history, int size) {
  if (runDark) {
    AddRunToHistory(runLength, history, size);
    runLength = 0;
  }
  runLength += size;
  AddRunToHistory(runLength, history, size);
  return CountFinderLikePatterns(history);
}

long LinePenalty(const Matrix &matrix, bool alongRows) {
  const int size = matrix.Size();
  long penalty = 0;
  for (int line = 0; line < size; line++) {
    bool runDark = false;
    int runLength = 0;
    RunHistory history{};
    for (int position = 0; position < size; position++) {
      const bool dark = alongRows ? matrix.IsDark(position, line)
                                  : matrix.IsDark(line, position);
      if (dark == runDark) {
        runLength++;
        if (runLength == PENALTY_RUN_LENGTH)
          penalty += RUN_PENALTY;
        else if (runLength > PENALTY_RUN_LENGTH)
          penalty++;
      } else {
        AddRunToHistory(runLength, history, size);
        if (!runDark)
          penalty += CountFinderLikePatterns(history) * FINDER_LIKE_PENALTY;
        runDark = dark;
        runLength = 1;
      }
    }
    penalty += FinishLineAndCountFinderLikePatterns(runDark, runLength, history, size) *
               FINDER_LIKE_PENALTY;
  }
  return penalty;
}

long PenaltyScore(const Matrix &matrix) {
  const int size = matrix.Size();
  long penalty = LinePenalty(matrix, true) + LinePenalty(matrix, false);

  for (int y = 0; y + 1 < size; y++) {
    for (int x = 0; x + 1 < size; x++) {
      const bool dark = matrix.IsDark(x, y);
      if (dark == matrix.IsDark(x + 1, y) && dark == matrix.IsDark(x, y + 1) &&
          dark == matrix.IsDark(x + 1, y + 1))
        penalty += BLOCK_PENALTY;
    }
  }

  long darkCount = 0;
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      darkCount += matrix.IsDark(x, y) ? 1 : 0;
  const long total = static_cast<long>(size) * size;
  const long balanceSteps =
      (std::labs(darkCount * 20 - total * 10) + total - 1) / total - 1;
  penalty += std::max(0L, balanceSteps) * BALANCE_PENALTY;
  return penalty;
}

}

int SizeOfVersion(int version) { return version * 4 + 17; }

int RawCodewords(int version) {
  int modules = (16 * version + 128) * version + 64;
  if (version >= 2) {
    const int alignmentCount = version / VERSION_SEVEN_STEP_DIVISOR + 2;
    modules -= (25 * alignmentCount - 10) * alignmentCount - 55;
    if (version >= FIRST_VERSION_WITH_VERSION_INFO)
      modules -= VERSION_INFO_BITS * 2;
  }
  return modules / 8;
}

int BlockCount(int version, int errorCorrection) {
  return BLOCK_COUNTS[errorCorrection][version];
}

int ErrorCorrectionCodewordsPerBlock(int version, int errorCorrection) {
  return ECC_CODEWORDS_PER_BLOCK[errorCorrection][version];
}

int DataCodewords(int version, int errorCorrection) {
  return RawCodewords(version) - BlockCount(version, errorCorrection) *
                                     ErrorCorrectionCodewordsPerBlock(version, errorCorrection);
}

int CharacterCountBits(int version) {
  return version <= LAST_VERSION_WITH_SHORT_COUNT ? SHORT_CHARACTER_COUNT_BITS
                                                  : LONG_CHARACTER_COUNT_BITS;
}

size_t ByteCapacity(int version, int errorCorrection) {
  const int countBits = CharacterCountBits(version);
  const size_t fitting = static_cast<size_t>(
      (DataCodewords(version, errorCorrection) * 8 - MODE_INDICATOR_BITS - countBits) / 8);
  const size_t countable = (size_t(1) << countBits) - 1;
  return std::min(fitting, countable);
}

size_t MaxByteCapacity() { return ByteCapacity(MAX_VERSION, ERROR_CORRECTION_LOW); }

const char *ErrorCorrectionName(int errorCorrection) {
  if (errorCorrection < 0 || errorCorrection >= ERROR_CORRECTION_COUNT)
    return "";
  return ERROR_CORRECTION_NAMES[errorCorrection];
}

std::vector<int> AlignmentPatternPositions(int version) {
  if (version < 2)
    return {};
  const int count = version / VERSION_SEVEN_STEP_DIVISOR + 2;
  const int step = version == VERSION_THIRTY_TWO
                       ? VERSION_THIRTY_TWO_ALIGNMENT_STEP
                       : (version * 4 + count * 2 + 1) / (count * 2 - 2) * 2;
  std::vector<int> positions(static_cast<size_t>(count));
  positions[0] = TIMING_COORDINATE;
  int position = SizeOfVersion(version) - 7;
  for (int i = count - 1; i >= 1; i--, position -= step)
    positions[static_cast<size_t>(i)] = position;
  return positions;
}

uint32_t FormatBits(int errorCorrection, int mask) {
  const uint32_t data =
      FORMAT_LEVEL_BITS[errorCorrection] << 3 | static_cast<uint32_t>(mask);
  uint32_t remainder = data;
  for (int i = 0; i < FORMAT_CHECK_BITS; i++)
    remainder = (remainder << 1) ^ ((remainder >> (FORMAT_CHECK_BITS - 1)) * FORMAT_GENERATOR);
  return ((data << FORMAT_CHECK_BITS) | remainder) ^ FORMAT_XOR_MASK;
}

uint32_t VersionBits(int version) {
  uint32_t remainder = static_cast<uint32_t>(version);
  for (int i = 0; i < VERSION_CHECK_BITS; i++)
    remainder = (remainder << 1) ^ ((remainder >> (VERSION_CHECK_BITS - 1)) * VERSION_GENERATOR);
  return static_cast<uint32_t>(version) << VERSION_CHECK_BITS | remainder;
}

std::vector<bool> FunctionModules(int version) {
  Matrix matrix(version);
  DrawFunctionPatterns(matrix, version);
  return matrix.FunctionMap();
}

bool MaskInverts(int mask, int x, int y) {
  switch (mask) {
  case 0: return (x + y) % 2 == 0;
  case 1: return y % 2 == 0;
  case 2: return x % 3 == 0;
  case 3: return (x + y) % 3 == 0;
  case 4: return (x / 3 + y / 2) % 2 == 0;
  case 5: return x * y % 2 + x * y % 3 == 0;
  case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
  case 7: return ((x + y) % 2 + x * y % 3) % 2 == 0;
  default: return false;
  }
}

bool Encode(const uint8_t *data, size_t length, Symbol &symbol) {
  int version = MIN_VERSION;
  while (version <= MAX_VERSION && length > ByteCapacity(version, ERROR_CORRECTION_LOW))
    version++;
  if (version > MAX_VERSION)
    return false;

  int errorCorrection = ERROR_CORRECTION_LOW;
  while (errorCorrection + 1 < ERROR_CORRECTION_COUNT &&
         length <= ByteCapacity(version, errorCorrection + 1))
    errorCorrection++;

  const Crypto::SecureBytes dataCodewords =
      BuildDataCodewords(data, length, version, errorCorrection);
  const Crypto::SecureBytes codewords =
      AddErrorCorrectionAndInterleave(dataCodewords, version, errorCorrection);

  Matrix matrix(version);
  DrawFunctionPatterns(matrix, version);
  DrawCodewords(matrix, codewords);

  int bestMask = 0;
  long bestPenalty = LONG_MAX;
  for (int mask = 0; mask < MASK_COUNT; mask++) {
    ApplyMask(matrix, mask);
    DrawFormat(matrix, errorCorrection, mask);
    const long penalty = PenaltyScore(matrix);
    if (penalty < bestPenalty) {
      bestMask = mask;
      bestPenalty = penalty;
    }
    ApplyMask(matrix, mask);
  }
  ApplyMask(matrix, bestMask);
  DrawFormat(matrix, errorCorrection, bestMask);

  symbol.version = version;
  symbol.size = matrix.Size();
  symbol.errorCorrection = errorCorrection;
  symbol.mask = bestMask;
  symbol.modules = matrix.TakeModules();
  return true;
}

}
