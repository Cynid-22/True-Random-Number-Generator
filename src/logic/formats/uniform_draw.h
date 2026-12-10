#pragma once
#include "../../crypto/secure_mem.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace CSPRNG {

inline constexpr size_t UNIFORM_DRAW_BYTES = 8;
inline constexpr size_t UNIFORM_TOP_UP_DRAWS = 64;

inline bool TryDrawBelow(const std::vector<uint8_t> &randomBytes, size_t &byteIndex,
                         uint64_t range, uint64_t &value) {
  const uint64_t rejectBelow = (0 - range) % range;
  while (byteIndex + UNIFORM_DRAW_BYTES <= randomBytes.size()) {
    uint64_t draw = 0;
    for (size_t i = 0; i < UNIFORM_DRAW_BYTES; i++)
      draw = (draw << 8) | randomBytes[byteIndex++];
    if (draw >= rejectBelow) {
      value = draw % range;
      return true;
    }
  }
  return false;
}

inline constexpr unsigned BYTE_VALUE_COUNT = 256;

inline unsigned DigitDrawAcceptBelow(unsigned radix) {
  return BYTE_VALUE_COUNT - BYTE_VALUE_COUNT % radix;
}

inline bool TryDrawDigit(const uint8_t *randomBytes, size_t byteCount, size_t &byteIndex,
                         unsigned radix, unsigned &digit) {
  const unsigned acceptBelow = DigitDrawAcceptBelow(radix);
  while (byteIndex < byteCount) {
    const unsigned draw = randomBytes[byteIndex++];
    if (draw < acceptBelow) {
      digit = draw % radix;
      return true;
    }
  }
  return false;
}

using MoreRandomBytes =std::function<std::vector<uint8_t>(size_t byteCount)>;

class UniformDraws {
public:
  explicit UniformDraws(const std::vector<uint8_t> &randomBytes,
                        MoreRandomBytes moreBytes = nullptr)
      : m_bytes(&randomBytes), m_moreBytes(std::move(moreBytes)) {}

  ~UniformDraws() { Crypto::SecureClearVector(m_topUp); }

  UniformDraws(const UniformDraws &) = delete;
  UniformDraws &operator=(const UniformDraws &) = delete;

  uint64_t Below(uint64_t range) {
    uint64_t value = 0;
    while (!TryDrawBelow(*m_bytes, m_byteIndex, range, value))
      TopUp();
    return value;
  }

  unsigned DigitBelow(unsigned radix) {
    unsigned digit = 0;
    while (!TryDrawDigit(m_bytes->data(), m_bytes->size(), m_byteIndex, radix, digit))
      TopUp();
    return digit;
  }

private:
  void TopUp() {
    if (!m_moreBytes)
      throw std::runtime_error("Not enough random bytes for the draws.");
    Crypto::SecureClearVector(m_topUp);
    m_topUp = m_moreBytes(UNIFORM_TOP_UP_DRAWS * UNIFORM_DRAW_BYTES);
    if (m_topUp.size() < UNIFORM_DRAW_BYTES)
      throw std::runtime_error("Not enough random bytes for the draws.");
    m_bytes = &m_topUp;
    m_byteIndex = 0;
  }

  const std::vector<uint8_t> *m_bytes;
  size_t m_byteIndex = 0;
  std::vector<uint8_t> m_topUp;
  MoreRandomBytes m_moreBytes;
};

}
