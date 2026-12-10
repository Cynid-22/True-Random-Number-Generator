#include "key_formats.h"
#include "raw_data_format.h"
#include "../../../config/AppConfig.h"
#include <algorithm>
#include <cstring>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace CSPRNG {

static const char NEVER_REUSE_NONCE[] = "Never reuse a nonce with the same key.";
static const char RANDOM_GCM_NONCE_LIMIT[] =
    "Never reuse a nonce with the same key. With random nonces, encrypt at most "
    "2^32 messages per key (NIST SP 800-38D).";

static const KeyAlgorithm SECRET_KEY_ALGORITHMS[] = {
    {"AES-256", "AES", 32, "AES key for GCM, GCM-SIV, CCM, OCB, CBC or CTR mode.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"AES-192", "AES", 24,
     "AES key for GCM, CCM, OCB, CBC or CTR mode. RFC 8452 defines AES-GCM-SIV "
     "with 128 and 256-bit keys only.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"AES-128", "AES", 16, "AES key for GCM, GCM-SIV, CCM, OCB, CBC or CTR mode.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"AES-SIV (AES-256)", "AES", 64,
     "AES-SIV key (RFC 5297): two AES-256 keys, one for S2V and one for CTR.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"AES-SIV (AES-128)", "AES", 32,
     "AES-SIV key (RFC 5297): two AES-128 keys, one for S2V and one for CTR.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"ChaCha20 / XChaCha20", "ChaCha20 and Salsa20", 32,
     "Key for ChaCha20, ChaCha20-Poly1305 (RFC 8439) and XChaCha20-Poly1305.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"Salsa20 / XSalsa20", "ChaCha20 and Salsa20", 32,
     "Key for Salsa20, XSalsa20 and NaCl secretbox.", nullptr,
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"Salsa20 (16-byte key)", "ChaCha20 and Salsa20", 16,
     "Salsa20 with its shorter key; use the 32-byte key unless a system needs "
     "this one.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"SM4", "Other block ciphers", 16, "SM4 key (GB/T 32907) for GCM, CBC or CTR mode.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"ARIA-256", "Other block ciphers", 32,
     "ARIA key (RFC 5794) for GCM, CBC or CTR mode.", nullptr,
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"ARIA-192", "Other block ciphers", 24,
     "ARIA key (RFC 5794) for GCM, CBC or CTR mode.", nullptr,
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"ARIA-128", "Other block ciphers", 16,
     "ARIA key (RFC 5794) for GCM, CBC or CTR mode.", nullptr,
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"Camellia-256", "Other block ciphers", 32,
     "Camellia key (RFC 3713) for GCM, CBC or CTR mode.", nullptr,
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"Camellia-192", "Other block ciphers", 24,
     "Camellia key (RFC 3713) for GCM, CBC or CTR mode.", nullptr,
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"Camellia-128", "Other block ciphers", 16,
     "Camellia key (RFC 3713) for GCM, CBC or CTR mode.", nullptr,
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"HMAC-SHA-256", "HMAC", 32,
     "HMAC key as long as the hash output (RFC 2104); also an HS256 JWT secret "
     "(RFC 7518).",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"HMAC-SHA-384", "HMAC", 48,
     "HMAC key as long as the hash output (RFC 2104); also an HS384 JWT secret "
     "(RFC 7518).",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"HMAC-SHA-512", "HMAC", 64,
     "HMAC key as long as the hash output (RFC 2104); also an HS512 JWT secret "
     "(RFC 7518).",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"3DES (3 keys)", "Legacy", 24,
     "Triple DES key with odd parity bits (168 key bits).",
     "Legacy: about 112 bits of security; NIST disallowed Triple DES for "
     "encryption after 2023. Use it only for old systems.",
     KEY_VALUE_DES_ODD_PARITY, PEM_NONE},
    {"3DES (2 keys)", "Legacy", 16,
     "Two-key Triple DES key with odd parity bits (112 key bits).",
     "Legacy: about 80 bits of security; NIST disallowed it for encryption after "
     "2015. Use it only for old systems.",
     KEY_VALUE_DES_ODD_PARITY, PEM_NONE},
    {"DES", "Legacy", 8, "Single DES key with odd parity bits (56 key bits).",
     "Broken: a 56-bit key can be found by brute force. Use it only to read old "
     "data.",
     KEY_VALUE_DES_ODD_PARITY, PEM_NONE},
    {"Custom size", "Custom", CUSTOM_KEY_BYTE_COUNT, "Any number of random bytes.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
};

static const KeyAlgorithm NONCE_ALGORITHMS[] = {
    {"AES-GCM", "AEAD nonces", 12,
     "96-bit nonce, the size AES-GCM is designed for (NIST SP 800-38D).",
     RANDOM_GCM_NONCE_LIMIT, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"AES-GCM-SIV", "AEAD nonces", 12, "96-bit nonce (RFC 8452).",
     "Reusing a nonce only shows whether two messages were identical, but use a "
     "fresh nonce for each message anyway.",
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"AES-CCM", "AEAD nonces", 12,
     "12-byte nonce, leaving a 3-byte length field for messages under 16 MiB. "
     "CCM accepts 7 to 13 bytes.",
     NEVER_REUSE_NONCE, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"AES-OCB", "AEAD nonces", 12,
     "96-bit nonce, the usual size for OCB (RFC 7253 accepts up to 15 bytes).",
     NEVER_REUSE_NONCE, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"ChaCha20-Poly1305", "AEAD nonces", 12, "96-bit nonce (RFC 8439).",
     "Never reuse a nonce with the same key. For random nonces, "
     "XChaCha20-Poly1305 is safer.",
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"XChaCha20-Poly1305", "AEAD nonces", 24,
     "192-bit nonce, long enough to pick at random for any number of messages.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"SM4 / ARIA / Camellia-GCM", "AEAD nonces", 12, "96-bit GCM nonce.",
     RANDOM_GCM_NONCE_LIMIT, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"AES-CBC IV", "Block cipher IVs", 16,
     "Block-sized IV. CBC needs an IV no one can predict, new for every message.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"AES-CTR counter block", "Block cipher IVs", 16,
     "Full 16-byte initial counter block.",
     "Never let counter values repeat under the same key.", KEY_VALUE_ANY_BYTES,
     PEM_NONE},
    {"AES-SIV nonce", "Block cipher IVs", 16,
     "Nonce passed to AES-SIV (RFC 5297) as its last associated data item. Any "
     "length works; 16 bytes is common.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"SM4 / ARIA / Camellia-CBC or CTR", "Block cipher IVs", 16,
     "Block-sized IV or initial counter block.",
     "CBC IVs must be unpredictable; CTR counter values must never repeat under "
     "the same key.",
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"XSalsa20 / NaCl secretbox", "Stream ciphers", 24,
     "192-bit nonce, long enough to pick at random.", nullptr,
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"Salsa20", "Stream ciphers", 8, "64-bit nonce.",
     "Too short to pick at random for many messages per key; use XSalsa20 or a "
     "counter.",
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"3DES / DES-CBC IV", "Legacy", 8, "Block-sized IV for the 8-byte DES block.",
     "Legacy: DES is broken and NIST disallowed Triple DES for encryption after "
     "2023.",
     KEY_VALUE_ANY_BYTES, PEM_NONE},
    {"Custom size", "Custom", CUSTOM_KEY_BYTE_COUNT, "Any number of random bytes.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
};

static const KeyAlgorithm PRIVATE_KEY_ALGORITHMS[] = {
    {"Ed25519", "Curve25519", 32,
     "Ed25519 signing key: the 32-byte seed of RFC 8032. The public key is "
     "derived from it.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_ED25519},
    {"X25519", "Curve25519", 32,
     "X25519 key agreement private key (RFC 7748). Clamping is applied when the "
     "key is used.",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_X25519},
    {"P-256 (secp256r1)", "NIST curves (ECDSA, ECDH)", 32,
     "P-256 private key, drawn evenly from 1 to n-1 (FIPS 186-5).", nullptr,
     KEY_VALUE_P256_SCALAR, PEM_P256},
    {"P-384 (secp384r1)", "NIST curves (ECDSA, ECDH)", 48,
     "P-384 private key, drawn evenly from 1 to n-1 (FIPS 186-5).", nullptr,
     KEY_VALUE_P384_SCALAR, PEM_P384},
    {"P-521 (secp521r1)", "NIST curves (ECDSA, ECDH)", 66,
     "P-521 private key: 521 bits in 66 bytes, drawn evenly from 1 to n-1 "
     "(FIPS 186-5).",
     nullptr, KEY_VALUE_P521_SCALAR, PEM_P521},
    {"ML-KEM seed", "Post-quantum", 64,
     "64-byte seed (d and z) that ML-KEM-512, -768 and -1024 expand into a key "
     "pair (FIPS 203).",
     nullptr, KEY_VALUE_ANY_BYTES, PEM_NONE},
};

static const uint8_t P256_ORDER[32] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xBC, 0xE6, 0xFA, 0xAD, 0xA7, 0x17,
    0x9E, 0x84, 0xF3, 0xB9, 0xCA, 0xC2, 0xFC, 0x63, 0x25, 0x51};

static const uint8_t P384_ORDER[48] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xC7, 0x63, 0x4D, 0x81, 0xF4, 0x37, 0x2D, 0xDF, 0x58, 0x1A, 0x0D, 0xB2,
    0x48, 0xB0, 0xA7, 0x7A, 0xEC, 0xEC, 0x19, 0x6A, 0xCC, 0xC5, 0x29, 0x73};

static const uint8_t P521_ORDER[66] = {
    0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFA, 0x51, 0x86, 0x87, 0x83, 0xBF, 0x2F, 0x96, 0x6B, 0x7F, 0xCC,
    0x01, 0x48, 0xF7, 0x09, 0xA5, 0xD0, 0x3B, 0xB5, 0xC9, 0xB8, 0x89,
    0x9C, 0x47, 0xAE, 0xBB, 0x6F, 0xB7, 0x1E, 0x91, 0x38, 0x64, 0x09};

static constexpr uint8_t P521_TOP_BYTE_MASK = 0x01;

static const uint8_t ED25519_PKCS8_PREFIX[] = {
    0x30, 0x2E, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06,
    0x03, 0x2B, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20};

static const uint8_t X25519_PKCS8_PREFIX[] = {
    0x30, 0x2E, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06,
    0x03, 0x2B, 0x65, 0x6E, 0x04, 0x22, 0x04, 0x20};

static const uint8_t P256_PKCS8_PREFIX[] = {
    0x30, 0x41, 0x02, 0x01, 0x00, 0x30, 0x13, 0x06, 0x07, 0x2A, 0x86, 0x48,
    0xCE, 0x3D, 0x02, 0x01, 0x06, 0x08, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x03,
    0x01, 0x07, 0x04, 0x27, 0x30, 0x25, 0x02, 0x01, 0x01, 0x04, 0x20};

static const uint8_t P384_PKCS8_PREFIX[] = {
    0x30, 0x4E, 0x02, 0x01, 0x00, 0x30, 0x10, 0x06, 0x07, 0x2A, 0x86,
    0x48, 0xCE, 0x3D, 0x02, 0x01, 0x06, 0x05, 0x2B, 0x81, 0x04, 0x00,
    0x22, 0x04, 0x37, 0x30, 0x35, 0x02, 0x01, 0x01, 0x04, 0x30};

static const uint8_t P521_PKCS8_PREFIX[] = {
    0x30, 0x60, 0x02, 0x01, 0x00, 0x30, 0x10, 0x06, 0x07, 0x2A, 0x86,
    0x48, 0xCE, 0x3D, 0x02, 0x01, 0x06, 0x05, 0x2B, 0x81, 0x04, 0x00,
    0x23, 0x04, 0x49, 0x30, 0x47, 0x02, 0x01, 0x01, 0x04, 0x42};

static const char PEM_HEADER[] = "-----BEGIN PRIVATE KEY-----\n";
static const char PEM_FOOTER[] = "-----END PRIVATE KEY-----";
static constexpr size_t PEM_LINE_LENGTH = 64;
static const char JWK_PREFIX[] = "{\"kty\":\"oct\",\"k\":\"";
static const char JWK_SUFFIX[] = "\"}";

static const char *const KEY_ENCODING_NAMES[KEY_ENCODING_COUNT] = {
    "Hex", "Base64", "Base64 URL", "JWK", "PEM (PKCS#8)"};

KeyAlgorithmList KeyAlgorithmsOf(int kind) {
  switch (kind) {
  case KEY_KIND_NONCE:
    return {NONCE_ALGORITHMS, static_cast<int>(std::size(NONCE_ALGORITHMS))};
  case KEY_KIND_PRIVATE_KEY:
    return {PRIVATE_KEY_ALGORITHMS,
            static_cast<int>(std::size(PRIVATE_KEY_ALGORITHMS))};
  default:
    return {SECRET_KEY_ALGORITHMS,
            static_cast<int>(std::size(SECRET_KEY_ALGORITHMS))};
  }
}

int SelectedKeyAlgorithmIndex(const OutputSettings &settings) {
  const int kind = KeyKindOf(settings.outputFormat);
  return std::clamp(settings.keyAlgorithm[kind], 0, KeyAlgorithmsOf(kind).count - 1);
}

const KeyAlgorithm &SelectedKeyAlgorithm(const OutputSettings &settings) {
  const KeyAlgorithm *algorithms =
      KeyAlgorithmsOf(KeyKindOf(settings.outputFormat)).algorithms;
  return algorithms[SelectedKeyAlgorithmIndex(settings)];
}

int KeyByteCount(const OutputSettings &settings) {
  const KeyAlgorithm &algorithm = SelectedKeyAlgorithm(settings);
  if (!algorithm.HasCustomSize())
    return algorithm.byteCount;
  return std::clamp(settings.keyCustomByteCount[KeyKindOf(settings.outputFormat)],
                    AppConfig::KEY_MIN_CUSTOM_BYTES, AppConfig::KEY_MAX_CUSTOM_BYTES);
}

double KeyBits(const KeyAlgorithm &algorithm, int byteCount) {
  static constexpr double KEY_BITS_PER_DES_BYTE = 7.0;
  switch (algorithm.valueRule) {
  case KEY_VALUE_DES_ODD_PARITY:
    return KEY_BITS_PER_DES_BYTE * byteCount;
  case KEY_VALUE_P256_SCALAR:
    return 256.0;
  case KEY_VALUE_P384_SCALAR:
    return 384.0;
  case KEY_VALUE_P521_SCALAR:
    return 521.0;
  default:
    return 8.0 * byteCount;
  }
}

bool KeyEncodingFits(int kind, const KeyAlgorithm &algorithm, int encoding) {
  switch (encoding) {
  case KEY_ENCODING_HEX:
  case KEY_ENCODING_BASE64:
  case KEY_ENCODING_BASE64URL:
    return true;
  case KEY_ENCODING_JWK:
    return kind == KEY_KIND_SECRET_KEY;
  case KEY_ENCODING_PEM:
    return algorithm.pem != PEM_NONE;
  default:
    return false;
  }
}

int SelectedKeyEncoding(const OutputSettings &settings) {
  const int kind = KeyKindOf(settings.outputFormat);
  const int encoding = settings.keyEncoding[kind];
  return KeyEncodingFits(kind, SelectedKeyAlgorithm(settings), encoding)
             ? encoding
             : KEY_ENCODING_HEX;
}

const char *KeyEncodingName(int encoding) {
  if (encoding < 0 || encoding >= KEY_ENCODING_COUNT)
    return KEY_ENCODING_NAMES[KEY_ENCODING_HEX];
  return KEY_ENCODING_NAMES[encoding];
}

bool KeyItemsSpanLines(const OutputSettings &settings) {
  return IsKeyFormat(settings.outputFormat) &&
         SelectedKeyEncoding(settings) == KEY_ENCODING_PEM;
}

KeySpec KeySpecOf(const OutputSettings &settings) {
  const KeyAlgorithm &algorithm = SelectedKeyAlgorithm(settings);
  return {algorithm.valueRule, algorithm.pem, KeyByteCount(settings),
          SelectedKeyEncoding(settings), settings.keyHexUppercase};
}

static uint8_t WithOddParity(uint8_t value) {
  int keyBitOnes = 0;
  for (int bit = 1; bit < 8; bit++)
    keyBitOnes += (value >> bit) & 1;
  const uint8_t parityBit = (keyBitOnes % 2 == 0) ? 1 : 0;
  return static_cast<uint8_t>((value & 0xFE) | parityBit);
}

static bool IsScalarBelowOrderAndNonZero(const std::vector<uint8_t> &scalar,
                                         const uint8_t *order) {
  unsigned borrow = 0;
  uint8_t anyBitSet = 0;
  for (size_t i = scalar.size(); i-- > 0;) {
    const unsigned difference = static_cast<unsigned>(scalar[i]) - order[i] - borrow;
    borrow = (difference >> 8) & 1;
    anyBitSet |= scalar[i];
  }
  return borrow == 1 && anyBitSet != 0;
}

static bool ApplyValueRule(KeyValueRule rule, std::vector<uint8_t> &key) {
  switch (rule) {
  case KEY_VALUE_DES_ODD_PARITY:
    std::transform(key.begin(), key.end(), key.begin(), WithOddParity);
    return true;
  case KEY_VALUE_P256_SCALAR:
    return IsScalarBelowOrderAndNonZero(key, P256_ORDER);
  case KEY_VALUE_P384_SCALAR:
    return IsScalarBelowOrderAndNonZero(key, P384_ORDER);
  case KEY_VALUE_P521_SCALAR:
    key[0] &= P521_TOP_BYTE_MASK;
    return IsScalarBelowOrderAndNonZero(key, P521_ORDER);
  default:
    return true;
  }
}

static size_t ExpectedKeyByteCount(KeyValueRule rule, int byteCount) {
  switch (rule) {
  case KEY_VALUE_P256_SCALAR:
    return sizeof(P256_ORDER);
  case KEY_VALUE_P384_SCALAR:
    return sizeof(P384_ORDER);
  case KEY_VALUE_P521_SCALAR:
    return sizeof(P521_ORDER);
  default:
    return static_cast<size_t>(byteCount);
  }
}

static void Pkcs8PrefixOf(PrivateKeyPem pem, const uint8_t *&prefix, size_t &length) {
  switch (pem) {
  case PEM_ED25519:
    prefix = ED25519_PKCS8_PREFIX;
    length = sizeof(ED25519_PKCS8_PREFIX);
    return;
  case PEM_X25519:
    prefix = X25519_PKCS8_PREFIX;
    length = sizeof(X25519_PKCS8_PREFIX);
    return;
  case PEM_P256:
    prefix = P256_PKCS8_PREFIX;
    length = sizeof(P256_PKCS8_PREFIX);
    return;
  case PEM_P384:
    prefix = P384_PKCS8_PREFIX;
    length = sizeof(P384_PKCS8_PREFIX);
    return;
  case PEM_P521:
    prefix = P521_PKCS8_PREFIX;
    length = sizeof(P521_PKCS8_PREFIX);
    return;
  default:
    throw std::runtime_error("This key type has no PEM encoding.");
  }
}

static std::vector<char> EncodeBytes(const std::vector<uint8_t> &bytes, int rawEncoding,
                                     bool uppercase, std::vector<uint8_t> &binaryValue) {
  return GenerateRawData(bytes, static_cast<int>(bytes.size()), RAW_DATA_UNIT_BYTES,
                         rawEncoding, 0, uppercase, binaryValue);
}

static void Append(std::vector<char> &text, const char *part, size_t length) {
  text.insert(text.end(), part, part + length);
}

static std::vector<char> WrapInJwk(const std::vector<char> &base64Url) {
  std::vector<char> jwk;
  jwk.reserve(strlen(JWK_PREFIX) + base64Url.size() + strlen(JWK_SUFFIX));
  Append(jwk, JWK_PREFIX, strlen(JWK_PREFIX));
  Append(jwk, base64Url.data(), base64Url.size());
  Append(jwk, JWK_SUFFIX, strlen(JWK_SUFFIX));
  return jwk;
}

static std::vector<char> WrapInPem(const std::vector<char> &base64) {
  const size_t lineCount = (base64.size() + PEM_LINE_LENGTH - 1) / PEM_LINE_LENGTH;
  std::vector<char> pem;
  pem.reserve(strlen(PEM_HEADER) + base64.size() + lineCount + strlen(PEM_FOOTER));
  Append(pem, PEM_HEADER, strlen(PEM_HEADER));
  for (size_t lineStart = 0; lineStart < base64.size(); lineStart += PEM_LINE_LENGTH) {
    const size_t lineLength = std::min(PEM_LINE_LENGTH, base64.size() - lineStart);
    Append(pem, base64.data() + lineStart, lineLength);
    pem.push_back('\n');
  }
  Append(pem, PEM_FOOTER, strlen(PEM_FOOTER));
  return pem;
}

static std::vector<char> EncodePrivateKeyPem(const std::vector<uint8_t> &key,
                                             PrivateKeyPem pem,
                                             std::vector<uint8_t> &binaryValue) {
  const uint8_t *prefix = nullptr;
  size_t prefixLength = 0;
  Pkcs8PrefixOf(pem, prefix, prefixLength);

  std::vector<uint8_t> der;
  std::vector<uint8_t> unusedBinary;
  std::vector<char> base64;
  try {
    der.reserve(prefixLength + key.size());
    der.insert(der.end(), prefix, prefix + prefixLength);
    der.insert(der.end(), key.begin(), key.end());
    base64 = EncodeBytes(der, RAW_BASE64, false, unusedBinary);
    std::vector<char> text = WrapInPem(base64);
    Crypto::SecureClearVector(base64);
    Crypto::SecureClearVector(unusedBinary);
    binaryValue = std::move(der);
    return text;
  } catch (...) {
    Crypto::SecureClearVector(der);
    Crypto::SecureClearVector(unusedBinary);
    Crypto::SecureClearVector(base64);
    throw;
  }
}

static std::vector<char> EncodeKey(const std::vector<uint8_t> &key, const KeySpec &spec,
                                   std::vector<uint8_t> &binaryValue) {
  switch (spec.encoding) {
  case KEY_ENCODING_BASE64:
    return EncodeBytes(key, RAW_BASE64, false, binaryValue);
  case KEY_ENCODING_BASE64URL:
    return EncodeBytes(key, RAW_BASE64URL, false, binaryValue);
  case KEY_ENCODING_JWK: {
    std::vector<char> base64Url = EncodeBytes(key, RAW_BASE64URL, false, binaryValue);
    try {
      std::vector<char> jwk = WrapInJwk(base64Url);
      Crypto::SecureClearVector(base64Url);
      return jwk;
    } catch (...) {
      Crypto::SecureClearVector(base64Url);
      throw;
    }
  }
  case KEY_ENCODING_PEM:
    return EncodePrivateKeyPem(key, spec.pem, binaryValue);
  default:
    return EncodeBytes(key, RAW_HEX, spec.uppercase, binaryValue);
  }
}

std::vector<char> GenerateKey(const std::vector<uint8_t> &randomBytes,
                              const KeySpec &spec, bool &outsideValidRange,
                              std::vector<uint8_t> &binaryValue) {
  binaryValue.clear();
  outsideValidRange = false;
  const size_t keyByteCount = ExpectedKeyByteCount(spec.valueRule, spec.byteCount);
  if (spec.byteCount <= 0 || static_cast<size_t>(spec.byteCount) != keyByteCount ||
      randomBytes.size() < keyByteCount)
    throw std::runtime_error("Key: not enough random bytes.");

  std::vector<uint8_t> key(randomBytes.begin(), randomBytes.begin() + keyByteCount);
  try {
    if (!ApplyValueRule(spec.valueRule, key)) {
      Crypto::SecureClearVector(key);
      outsideValidRange = true;
      return {};
    }
    std::vector<char> text = EncodeKey(key, spec, binaryValue);
    Crypto::SecureClearVector(key);
    return text;
  } catch (...) {
    Crypto::SecureClearVector(key);
    Crypto::SecureClearVector(binaryValue);
    throw;
  }
}

}
