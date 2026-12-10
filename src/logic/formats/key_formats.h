#pragma once
#include <cstdint>
#include <vector>
#include "../../core/output_settings.h"

namespace CSPRNG {

enum KeyValueRule : int {
    KEY_VALUE_ANY_BYTES = 0,
    KEY_VALUE_DES_ODD_PARITY = 1,
    KEY_VALUE_P256_SCALAR = 2,
    KEY_VALUE_P384_SCALAR = 3,
    KEY_VALUE_P521_SCALAR = 4
};

enum PrivateKeyPem : int {
    PEM_NONE = 0,
    PEM_ED25519 = 1,
    PEM_X25519 = 2,
    PEM_P256 = 3,
    PEM_P384 = 4,
    PEM_P521 = 5
};

inline constexpr int CUSTOM_KEY_BYTE_COUNT = 0;

struct KeyAlgorithm {
    const char *name;
    const char *group;
    int byteCount;
    const char *about;
    const char *warning;
    KeyValueRule valueRule;
    PrivateKeyPem pem;

    bool HasCustomSize() const { return byteCount == CUSTOM_KEY_BYTE_COUNT; }
};

struct KeyAlgorithmList {
    const KeyAlgorithm *algorithms;
    int count;
};

struct KeySpec {
    KeyValueRule valueRule;
    PrivateKeyPem pem;
    int byteCount;
    int encoding;
    bool uppercase;
};

KeyAlgorithmList KeyAlgorithmsOf(int kind);

int SelectedKeyAlgorithmIndex(const OutputSettings &settings);

const KeyAlgorithm &SelectedKeyAlgorithm(const OutputSettings &settings);

int KeyByteCount(const OutputSettings &settings);

double KeyBits(const KeyAlgorithm &algorithm, int byteCount);

bool KeyEncodingFits(int kind, const KeyAlgorithm &algorithm, int encoding);

int SelectedKeyEncoding(const OutputSettings &settings);

const char *KeyEncodingName(int encoding);

bool KeyItemsSpanLines(const OutputSettings &settings);

KeySpec KeySpecOf(const OutputSettings &settings);

std::vector<char> GenerateKey(
    const std::vector<uint8_t> &randomBytes,
    const KeySpec &spec,
    bool &outsideValidRange,
    std::vector<uint8_t> &binaryValue);

}
