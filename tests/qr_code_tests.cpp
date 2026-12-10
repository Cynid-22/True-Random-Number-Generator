#include "test_framework.h"
#include "../src/logic/formats/qr_code.h"
#include "../src/logic/output_items.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <cstring>
#include <string>
#include <vector>

using QrCode::Symbol;

namespace {

constexpr int LEVELS = QrCode::ERROR_CORRECTION_COUNT;
constexpr int VERSIONS = QrCode::MAX_VERSION;
constexpr int GALOIS_FIELD_REDUCTION = 0x11D;
constexpr int GALOIS_FIELD_ORDER = 255;
constexpr uint32_t FORMAT_GENERATOR = 0x537;
constexpr uint32_t FORMAT_XOR_MASK = 0x5412;
constexpr uint32_t VERSION_GENERATOR = 0x1F25;
constexpr int FORMAT_BIT_COUNT = 15;
constexpr int VERSION_BIT_COUNT = 18;

constexpr int TOTAL_CODEWORDS[VERSIONS] = {
    26,   44,   70,   100,  134,  172,  196,  242,  292,  346,  404,  466,  532,  581,
    655,  733,  815,  901,  991,  1085, 1156, 1258, 1364, 1474, 1588, 1706, 1828, 1921,
    2051, 2185, 2323, 2465, 2611, 2761, 2876, 3034, 3196, 3362, 3532, 3706};

constexpr int DATA_CODEWORDS[LEVELS][VERSIONS] = {
    {19,   34,   55,   80,   108,  136,  156,  194,  232,  274,  324,  370,  428,  461,
     523,  589,  647,  721,  795,  861,  932,  1006, 1094, 1174, 1276, 1370, 1468, 1531,
     1631, 1735, 1843, 1955, 2071, 2191, 2306, 2434, 2566, 2702, 2812, 2956},
    {16,   28,   44,   64,   86,   108,  124,  154,  182,  216,  254,  290,  334,  365,
     415,  453,  507,  563,  627,  669,  714,  782,  860,  914,  1000, 1062, 1128, 1193,
     1267, 1373, 1455, 1541, 1631, 1725, 1812, 1914, 1992, 2102, 2216, 2334},
    {13,   22,   34,   48,   62,   76,   88,   110,  132,  154,  180,  206,  244,  261,
     295,  325,  367,  397,  445,  485,  512,  568,  614,  664,  718,  754,  808,  871,
     911,  985,  1033, 1115, 1171, 1231, 1286, 1354, 1426, 1502, 1582, 1666},
    {9,    16,   26,   36,   46,   60,   66,   86,   100,  122,  140,  158,  180,  197,
     223,  253,  283,  313,  341,  385,  406,  442,  464,  514,  538,  596,  628,  661,
     701,  745,  793,  845,  901,  961,  986,  1054, 1096, 1142, 1222, 1276}};

constexpr int REMAINDER_BITS[VERSIONS] = {0, 7, 7, 7, 7, 7, 0, 0, 0, 0, 0, 0, 0, 3,
                                          3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 3,
                                          3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 0, 0};

const char *const FORMAT_STRINGS[LEVELS][QrCode::MASK_COUNT] = {
    {"111011111000100", "111001011110011", "111110110101010", "111100010011101",
     "110011000101111", "110001100011000", "110110001000001", "110100101110110"},
    {"101010000010010", "101000100100101", "101111001111100", "101101101001011",
     "100010111111001", "100000011001110", "100111110010111", "100101010100000"},
    {"011010101011111", "011000001101000", "011111100110001", "011101000000110",
     "010010010110100", "010000110000011", "010111011011010", "010101111101101"},
    {"001011010001001", "001001110111110", "001110011100111", "001100111010000",
     "000011101100010", "000001001010101", "000110100001100", "000100000111011"}};

const char *const HUNTER2_ROWS[] = {
    "#######.#.#.#.#######",
    "#.....#..#....#.....#",
    "#.###.#..#.##.#.###.#",
    "#.###.#.##.##.#.###.#",
    "#.###.#..#..#.#.###.#",
    "#.....#..##.#.#.....#",
    "#######.#.#.#.#######",
    ".........##.#........",
    "..#.###.###..#...#..#",
    "#.####..#..#.#.#....#",
    "...#..#.###.###.#####",
    "..##.....###..###..#.",
    "..#.#.#..###.##.#....",
    "........##.####.#.###",
    "#######....#....#..##",
    "#.....#.###.#####...#",
    "#.###.#.##.####.##.##",
    "#.###.#...##..#.#..#.",
    "#.###.#.#...#.###.#.#",
    "#.....#....#..#....#.",
    "#######........##..##",
};

const char *const HEX_DIGITS_TEN_TIMES_ROWS[] = {
    "#######...######...#.#..#..#.#####..#...#.#######",
    "#.....#.#.#..##.##..#.#.#####.....#.#.###.#.....#",
    "#.###.#....##.#......#..#.#.#.#.##.#...##.#.###.#",
    "#.###.#.###..##..#.#...#...#.#.#.#..#..#..#.###.#",
    "#.###.#...##...#..#..######.###.##...#....#.###.#",
    "#.....#.###.#.#...##.##...#.......#####...#.....#",
    "#######.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#.#######",
    ".........##....#.#...##...#.###.##.#.#...........",
    "#####.#####.#...###.#.######..##....##..##.#.#.#.",
    "#.####.##..#.###...#.#......###.##.....#.#####.#.",
    ".....##.##.#...##.##...#.##.......######......#.#",
    "...###.####..#...##..#.#..#.###.##...#....#.##.#.",
    "...####.###....#..#...#.##.#..##...###..##.#..#.#",
    "###..#.###.###..#####.#..#.#####.#.##..#.##.#..#.",
    "....#####.##..#####.#####.#.......#####.#....#..#",
    "#####...##...#..#.###.#.#.#.###.##...#.#.##.##...",
    "#.#...#..###.#..###.##..##.#.###.####.#.#.##..#.#",
    "######..####..##...#.#...#.#####.#.##..#.##.#..#.",
    "....#.###.##.##..#.#.####.#.......#####.#....#..#",
    ".#.#.#.#......#.....##......###.##...#.#.##.##...",
    "##..#.#.#..#.##..#.#..####.#.###.####.#.#.##..#.#",
    ".#.......##.#..#..#..#.###...###.#..#..#.###...#.",
    "..#.########.....###.######.....#.###########...#",
    "....#...#....#.#.##...#...#.###.##...#..#...##.##",
    "..###.#.##..##..#######.#.##...#..#######.#.#.#.#",
    ".####...#.###.##.....##...#...##.#..#..##...#..#.",
    ".#..#####.##...#..#..######..#..#.#####.#####...#",
    "##..##.##....#...##.#####.#.######...#.......#.##",
    ".#.#..##.#.....#..#........#......######.##.#.#.#",
    "#.#.......#.##..##########.#..#..#.#.....###...#.",
    "......###.###..####.#..###...#..#.#.########.##.#",
    "#..#.......##.#.#..##.###.#.#.###.....#......#..#",
    "###.#.#..##.##..#.###.#....#..#..#.##..####.#.#.#",
    "##.###...#..#.##.#.....##.##..#..#.#...#.###...#.",
    "....###.##...##.##.####.##...#..#.#.########.##.#",
    ".#####....#...##...#.#.##.#.#.###.....#.....##..#",
    ".#..#.#..######..#.#.##....#..#..#.##..####.#.#.#",
    ".#..##....#.#..#..#..#.##.#.#.####.....#...#...#.",
    ".#...####.###.....##....##.#.#.#..#.#####.##..#.#",
    ".###...####.####..#..####.#.#.###.....#..#..##..#",
    "###...#..##..#..#.##########.##....###.######.#.#",
    "........#..##.##.#...##...#.#.####...#.##...#..#.",
    "#######.#####..##.#.#.#.#.##.#.#..#.#.###.#.#.#.#",
    "#.....#....###.#.###.##...#.#.###.....###...##...",
    "#.###.#.###.#..#..#..#######.##....###.######.###",
    "#.###.#.####.#..#####......##.#.##.###..#######..",
    "#.###.#.##...#.##.#.#..#####.#.#..#.#.##.....#...",
    "#.....#.####....#####..#.#..#.###......#..#..#..#",
    "#######.#....#..#.####..#.##.....#####.#.#..#.###",
};

std::vector<uint8_t> BytesOf(const std::string &text) {
    return std::vector<uint8_t>(text.begin(), text.end());
}

std::vector<uint8_t> PatternBytes(size_t length) {
    std::vector<uint8_t> bytes(length);
    for (size_t i = 0; i < length; i++)
        bytes[i] = static_cast<uint8_t>(i * 37 + 11);
    return bytes;
}

std::string HexDigitsTenTimes() {
    std::string text;
    for (int i = 0; i < 10; i++)
        text += "0123456789abcdef";
    return text;
}

bool EncodeBytes(const std::vector<uint8_t> &data, Symbol &symbol) {
    return QrCode::Encode(data.data(), data.size(), symbol);
}

template <size_t RowCount>
bool MatchesRows(const Symbol &symbol, const char *const (&rows)[RowCount]) {
    if (symbol.size != static_cast<int>(RowCount))
        return false;
    for (int y = 0; y < symbol.size; y++)
        for (int x = 0; x < symbol.size; x++)
            if (symbol.IsDark(x, y) != (rows[y][x] == '#'))
                return false;
    return true;
}

std::string BitString(uint32_t value, int bitCount) {
    std::string text;
    for (int bit = bitCount - 1; bit >= 0; bit--)
        text.push_back(((value >> bit) & 1) ? '1' : '0');
    return text;
}

int HighestBit(uint32_t value) {
    int bit = -1;
    while (value) {
        value >>= 1;
        bit++;
    }
    return bit;
}

uint32_t PolynomialRemainder(uint32_t value, uint32_t generator) {
    const int generatorDegree = HighestBit(generator);
    while (HighestBit(value) >= generatorDegree)
        value ^= generator << (HighestBit(value) - generatorDegree);
    return value;
}

class GaloisField {
public:
    GaloisField() {
        int value = 1;
        for (int i = 0; i < GALOIS_FIELD_ORDER; i++) {
            m_exp[i] = static_cast<uint8_t>(value);
            m_log[value] = i;
            value <<= 1;
            if (value & 0x100)
                value ^= GALOIS_FIELD_REDUCTION;
        }
    }

    uint8_t Power(int exponent) const { return m_exp[exponent % GALOIS_FIELD_ORDER]; }

    uint8_t Multiply(uint8_t a, uint8_t b) const {
        if (a == 0 || b == 0)
            return 0;
        return m_exp[(m_log[a] + m_log[b]) % GALOIS_FIELD_ORDER];
    }

private:
    std::array<uint8_t, GALOIS_FIELD_ORDER> m_exp{};
    std::array<int, 256> m_log{};
};

bool SyndromesAreZero(const std::vector<uint8_t> &block, int eccLength) {
    static const GaloisField field;
    for (int root = 0; root < eccLength; root++) {
        const uint8_t point = field.Power(root);
        const uint8_t value = std::accumulate(
            block.begin(), block.end(), uint8_t(0), [&point](uint8_t sum, uint8_t codeword) {
                return static_cast<uint8_t>(field.Multiply(sum, point) ^ codeword);
            });
        if (value != 0)
            return false;
    }
    return true;
}

uint32_t ReadFormatBits(const Symbol &symbol, bool secondCopy) {
    const int size = symbol.size;
    uint32_t bits = 0;
    auto put = [&bits, &symbol](int bit, int x, int y) {
        if (symbol.IsDark(x, y))
            bits |= 1u << bit;
    };
    if (!secondCopy) {
        for (int i = 0; i <= 5; i++)
            put(i, 8, i);
        put(6, 8, 7);
        put(7, 8, 8);
        put(8, 7, 8);
        for (int i = 9; i < FORMAT_BIT_COUNT; i++)
            put(i, 14 - i, 8);
    } else {
        for (int i = 0; i < 8; i++)
            put(i, size - 1 - i, 8);
        for (int i = 8; i < FORMAT_BIT_COUNT; i++)
            put(i, 8, size - 15 + i);
    }
    return bits;
}

uint32_t ReadVersionBits(const Symbol &symbol, bool lowerLeftCopy) {
    uint32_t bits = 0;
    for (int i = 0; i < VERSION_BIT_COUNT; i++) {
        const int along = symbol.size - 11 + i % 3;
        const int across = i / 3;
        const bool dark = lowerLeftCopy ? symbol.IsDark(across, along)
                                        : symbol.IsDark(along, across);
        if (dark)
            bits |= 1u << i;
    }
    return bits;
}

std::vector<uint8_t> ReadCodewords(const Symbol &symbol) {
    const int size = symbol.size;
    const std::vector<bool> function = QrCode::FunctionModules(symbol.version);
    const size_t bitCount = static_cast<size_t>(QrCode::RawCodewords(symbol.version)) * 8;
    std::vector<uint8_t> codewords(bitCount / 8, 0);
    size_t bitIndex = 0;
    for (int right = size - 1; right >= 1; right -= 2) {
        if (right == 6)
            right = 5;
        const bool upward = ((right + 1) & 2) == 0;
        for (int vertical = 0; vertical < size; vertical++) {
            for (int column = 0; column < 2; column++) {
                const int x = right - column;
                const int y = upward ? size - 1 - vertical : vertical;
                if (function[static_cast<size_t>(y) * size + x] || bitIndex >= bitCount)
                    continue;
                const bool dark = symbol.IsDark(x, y) != QrCode::MaskInverts(symbol.mask, x, y);
                if (dark)
                    codewords[bitIndex >> 3] |= static_cast<uint8_t>(0x80 >> (bitIndex & 7));
                bitIndex++;
            }
        }
    }
    return codewords;
}

struct Blocks {
    std::vector<std::vector<uint8_t>> withEcc;
    std::vector<uint8_t> data;
};

Blocks Deinterleave(const std::vector<uint8_t> &codewords, int version, int level) {
    const int blockCount = QrCode::BlockCount(version, level);
    const int eccLength = QrCode::ErrorCorrectionCodewordsPerBlock(version, level);
    const int raw = QrCode::RawCodewords(version);
    const int shortBlockCount = blockCount - raw % blockCount;
    const int shortBlockLength = raw / blockCount;
    const int shortDataLength = shortBlockLength - eccLength;

    std::vector<std::vector<uint8_t>> padded(
        static_cast<size_t>(blockCount), std::vector<uint8_t>(shortBlockLength + 1, 0));
    size_t next = 0;
    for (int i = 0; i <= shortBlockLength; i++)
        for (int j = 0; j < blockCount; j++)
            if (i != shortDataLength || j >= shortBlockCount)
                padded[j][i] = codewords[next++];

    Blocks blocks;
    for (int j = 0; j < blockCount; j++) {
        std::vector<uint8_t> block = padded[j];
        if (j < shortBlockCount)
            block.erase(block.begin() + shortDataLength);
        const size_t dataLength = block.size() - static_cast<size_t>(eccLength);
        blocks.data.insert(blocks.data.end(), block.begin(), block.begin() + dataLength);
        blocks.withEcc.push_back(block);
    }
    return blocks;
}

class BitReader {
public:
    explicit BitReader(const std::vector<uint8_t> &bytes) : m_bytes(bytes) {}

    uint32_t Read(int bitCount) {
        uint32_t value = 0;
        for (int i = 0; i < bitCount; i++) {
            value = (value << 1) | ((m_bytes[m_position >> 3] >> (7 - (m_position & 7))) & 1);
            m_position++;
        }
        return value;
    }

    size_t Position() const { return m_position; }
    size_t BitCount() const { return m_bytes.size() * 8; }

private:
    const std::vector<uint8_t> &m_bytes;
    size_t m_position = 0;
};

bool DataCodewordsCarry(const std::vector<uint8_t> &data, int version,
                        const std::vector<uint8_t> &expected) {
    BitReader reader(data);
    if (reader.Read(4) != 0x4)
        return false;
    if (reader.Read(QrCode::CharacterCountBits(version)) != expected.size())
        return false;
    if (std::any_of(expected.begin(), expected.end(),
                    [&reader](uint8_t byte) { return reader.Read(8) != byte; }))
        return false;

    const size_t terminatorBits = std::min<size_t>(4, reader.BitCount() - reader.Position());
    if (reader.Read(static_cast<int>(terminatorBits)) != 0)
        return false;
    const size_t alignmentBits = (8 - reader.Position() % 8) % 8;
    if (reader.Read(static_cast<int>(alignmentBits)) != 0)
        return false;
    const uint8_t padBytes[2] = {0xEC, 0x11};
    for (size_t pad = 0; reader.Position() < reader.BitCount(); pad ^= 1)
        if (reader.Read(8) != padBytes[pad])
            return false;
    return true;
}

bool DecodesBackTo(const Symbol &symbol, const std::vector<uint8_t> &expected) {
    const uint32_t format = QrCode::FormatBits(symbol.errorCorrection, symbol.mask);
    if (ReadFormatBits(symbol, false) != format || ReadFormatBits(symbol, true) != format)
        return false;
    if (!symbol.IsDark(8, symbol.size - 8))
        return false;
    if (symbol.version >= 7) {
        const uint32_t version = QrCode::VersionBits(symbol.version);
        if (ReadVersionBits(symbol, false) != version || ReadVersionBits(symbol, true) != version)
            return false;
    }

    const Blocks blocks =
        Deinterleave(ReadCodewords(symbol), symbol.version, symbol.errorCorrection);
    const int eccLength =
        QrCode::ErrorCorrectionCodewordsPerBlock(symbol.version, symbol.errorCorrection);
    const bool blocksCheckOut =
        std::all_of(blocks.withEcc.begin(), blocks.withEcc.end(),
                    [eccLength](const std::vector<uint8_t> &block) {
                        return SyndromesAreZero(block, eccLength);
                    });
    return blocksCheckOut && DataCodewordsCarry(blocks.data, symbol.version, expected);
}

bool HasFinderAt(const Symbol &symbol, int left, int top) {
    for (int dy = 0; dy < 7; dy++) {
        for (int dx = 0; dx < 7; dx++) {
            const int ring = std::max(std::abs(dx - 3), std::abs(dy - 3));
            if (symbol.IsDark(left + dx, top + dy) != (ring != 2))
                return false;
        }
    }
    return true;
}

}

TEST(QrCodeMatchesKnownSymbols) {
    Symbol symbol;
    CHECK(EncodeBytes(BytesOf("hunter2"), symbol));
    CHECK_EQ(symbol.version, 1);
    CHECK_EQ(symbol.errorCorrection, static_cast<int>(QrCode::ERROR_CORRECTION_HIGH));
    CHECK_EQ(symbol.mask, 0);
    CHECK(MatchesRows(symbol, HUNTER2_ROWS));

    CHECK(EncodeBytes(BytesOf(HexDigitsTenTimes()), symbol));
    CHECK_EQ(symbol.version, 8);
    CHECK_EQ(symbol.errorCorrection, static_cast<int>(QrCode::ERROR_CORRECTION_LOW));
    CHECK_EQ(symbol.mask, 2);
    CHECK(MatchesRows(symbol, HEX_DIGITS_TEN_TIMES_ROWS));
}

TEST(QrCodeTablesMatchTheStandard) {
    for (int version = 1; version <= VERSIONS; version++) {
        CHECK_EQ(QrCode::SizeOfVersion(version), 4 * version + 17);
        CHECK_EQ(QrCode::RawCodewords(version), TOTAL_CODEWORDS[version - 1]);

        const std::vector<bool> function = QrCode::FunctionModules(version);
        const size_t dataModules =
            static_cast<size_t>(std::count(function.begin(), function.end(), false));
        CHECK_EQ(dataModules, static_cast<size_t>(TOTAL_CODEWORDS[version - 1]) * 8 +
                                  REMAINDER_BITS[version - 1]);

        for (int level = 0; level < LEVELS; level++) {
            CHECK_EQ(QrCode::DataCodewords(version, level), DATA_CODEWORDS[level][version - 1]);
            const int blockCount = QrCode::BlockCount(version, level);
            const int raw = QrCode::RawCodewords(version);
            CHECK(blockCount > 0);
            if (blockCount > 0)
                CHECK(raw / blockCount >
                      QrCode::ErrorCorrectionCodewordsPerBlock(version, level));
        }
    }
}

TEST(QrCodeCapacitiesAndVersionChoice) {
    CHECK_EQ(QrCode::ByteCapacity(1, QrCode::ERROR_CORRECTION_LOW), size_t(17));
    CHECK_EQ(QrCode::ByteCapacity(1, QrCode::ERROR_CORRECTION_MEDIUM), size_t(14));
    CHECK_EQ(QrCode::ByteCapacity(1, QrCode::ERROR_CORRECTION_QUARTILE), size_t(11));
    CHECK_EQ(QrCode::ByteCapacity(1, QrCode::ERROR_CORRECTION_HIGH), size_t(7));
    CHECK_EQ(QrCode::ByteCapacity(40, QrCode::ERROR_CORRECTION_LOW), size_t(2953));
    CHECK_EQ(QrCode::ByteCapacity(40, QrCode::ERROR_CORRECTION_MEDIUM), size_t(2331));
    CHECK_EQ(QrCode::ByteCapacity(40, QrCode::ERROR_CORRECTION_QUARTILE), size_t(1663));
    CHECK_EQ(QrCode::ByteCapacity(40, QrCode::ERROR_CORRECTION_HIGH), size_t(1273));
    CHECK_EQ(QrCode::MaxByteCapacity(), size_t(2953));

    Symbol symbol;
    CHECK(EncodeBytes(PatternBytes(7), symbol));
    CHECK_EQ(symbol.version, 1);
    CHECK_EQ(symbol.errorCorrection, static_cast<int>(QrCode::ERROR_CORRECTION_HIGH));
    CHECK(EncodeBytes(PatternBytes(17), symbol));
    CHECK_EQ(symbol.version, 1);
    CHECK_EQ(symbol.errorCorrection, static_cast<int>(QrCode::ERROR_CORRECTION_LOW));
    CHECK(EncodeBytes(PatternBytes(18), symbol));
    CHECK_EQ(symbol.version, 2);
    CHECK(EncodeBytes(PatternBytes(2953), symbol));
    CHECK_EQ(symbol.version, 40);
    CHECK_EQ(symbol.size, 177);

    CHECK(!EncodeBytes(PatternBytes(2954), symbol));
}

TEST(QrCodeFormatAndVersionBits) {
    for (int level = 0; level < LEVELS; level++) {
        for (int mask = 0; mask < QrCode::MASK_COUNT; mask++) {
            const uint32_t bits = QrCode::FormatBits(level, mask);
            CHECK_EQ(BitString(bits, FORMAT_BIT_COUNT), std::string(FORMAT_STRINGS[level][mask]));
            CHECK_EQ(PolynomialRemainder(bits ^ FORMAT_XOR_MASK, FORMAT_GENERATOR), 0u);
        }
    }
    CHECK_EQ(QrCode::VersionBits(7), 0x07C94u);
    CHECK_EQ(QrCode::VersionBits(8), 0x085BCu);
    CHECK_EQ(QrCode::VersionBits(40), 0x28C69u);
    for (int version = 7; version <= VERSIONS; version++) {
        const uint32_t bits = QrCode::VersionBits(version);
        CHECK_EQ(bits >> 12, static_cast<uint32_t>(version));
        CHECK_EQ(PolynomialRemainder(bits, VERSION_GENERATOR), 0u);
    }
}

TEST(QrCodeAlignmentPatternPositions) {
    CHECK(QrCode::AlignmentPatternPositions(1).empty());
    CHECK(QrCode::AlignmentPatternPositions(2) == std::vector<int>({6, 18}));
    CHECK(QrCode::AlignmentPatternPositions(6) == std::vector<int>({6, 34}));
    CHECK(QrCode::AlignmentPatternPositions(7) == std::vector<int>({6, 22, 38}));
    CHECK(QrCode::AlignmentPatternPositions(14) == std::vector<int>({6, 26, 46, 66}));
    CHECK(QrCode::AlignmentPatternPositions(32) ==
          std::vector<int>({6, 34, 60, 86, 112, 138}));
    CHECK(QrCode::AlignmentPatternPositions(36) ==
          std::vector<int>({6, 24, 50, 76, 102, 128, 154}));
    CHECK(QrCode::AlignmentPatternPositions(40) ==
          std::vector<int>({6, 30, 58, 86, 114, 142, 170}));
}

TEST(QrCodeSymbolsDecodeBackToTheirBytes) {
    const size_t lengths[] = {0, 1, 7, 14, 17, 18, 41, 60, 100, 160, 271, 500, 1000, 2000, 2953};
    for (size_t length : lengths) {
        const std::vector<uint8_t> data = PatternBytes(length);
        Symbol symbol;
        CHECK(EncodeBytes(data, symbol));
        CHECK_EQ(symbol.size, QrCode::SizeOfVersion(symbol.version));
        CHECK(symbol.mask >= 0 && symbol.mask < QrCode::MASK_COUNT);
        CHECK(HasFinderAt(symbol, 0, 0));
        CHECK(HasFinderAt(symbol, symbol.size - 7, 0));
        CHECK(HasFinderAt(symbol, 0, symbol.size - 7));
        CHECK(DecodesBackTo(symbol, data));
    }

    const std::string multiLine = "-----BEGIN PRIVATE KEY-----\nMC4CAQAwBQYDK2VwBCIEIG7p0bYh1y0x"
                                  "U3+Qn1d3f2f1m6x8m0Yp6S9s0QJm2kq2\n-----END PRIVATE KEY-----";
    Symbol symbol;
    CHECK(EncodeBytes(BytesOf(multiLine), symbol));
    CHECK(DecodesBackTo(symbol, BytesOf(multiLine)));
}

TEST(ItemSpansSplitOutputLikeExports) {
    GeneratedOutputDetails numbered;
    numbered.numberedItems = true;
    const std::string numberedText = "1. abc\n\n2. de\n\n3. f";
    const std::vector<ItemSpan> numberedSpans =
        ItemSpansOf(numberedText.data(), numberedText.size(), numbered);
    CHECK_EQ(numberedSpans.size(), size_t(3));
    if (numberedSpans.size() == 3) {
        CHECK_EQ(numberedText.substr(numberedSpans[0].offset, numberedSpans[0].length), "abc");
        CHECK_EQ(numberedText.substr(numberedSpans[1].offset, numberedSpans[1].length), "de");
        CHECK_EQ(numberedText.substr(numberedSpans[2].offset, numberedSpans[2].length), "f");
    }

    GeneratedOutputDetails joined;
    joined.joinedItemLengths = {7, 5};
    joined.joinedSeparatorLength = 2;
    const std::string joinedText = "ab\ncd e\n\nf\ng h";
    const std::vector<ItemSpan> joinedSpans =
        ItemSpansOf(joinedText.data(), joinedText.size(), joined);
    CHECK_EQ(joinedSpans.size(), size_t(2));
    if (joinedSpans.size() == 2) {
        CHECK_EQ(joinedText.substr(joinedSpans[0].offset, joinedSpans[0].length), "ab\ncd e");
        CHECK_EQ(joinedText.substr(joinedSpans[1].offset, joinedSpans[1].length), "f\ng h");
    }
}
