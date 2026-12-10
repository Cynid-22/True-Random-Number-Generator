#include "test_framework.h"
#include "test_data.h"
#include "../src/core/app_state.h"
#include "../src/logic/formats/key_formats.h"
#include "../src/logic/output_export.h"
#include "../src/logic/output_generator.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

using CSPRNG::GenerationResult;
using CSPRNG::KeySpec;
using Entropy::EntropySource;
using Tests::BytesOf;
using Tests::HexToBytes;
using Tests::MICROPHONE_ONLY;
using Tests::TextOf;

namespace {

const char P256_ORDER_HEX[] =
    "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551";
const char P384_ORDER_HEX[] =
    "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf"
    "581a0db248b0a77aecec196accc52973";
const char P521_ORDER_HEX[] =
    "01ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
    "fffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e9138"
    "6409";

const char ED25519_PKCS8_PREFIX_HEX[] = "302e020100300506032b657004220420";
const char X25519_PKCS8_PREFIX_HEX[] = "302e020100300506032b656e04220420";
const char P256_PKCS8_PREFIX_HEX[] =
    "3041020100301306072a8648ce3d020106082a8648ce3d030107042730250201010420";
const char P384_PKCS8_PREFIX_HEX[] =
    "304e020100301006072a8648ce3d020106052b81040022043730350201010430";
const char P521_PKCS8_PREFIX_HEX[] =
    "3060020100301006072a8648ce3d020106052b81040023044930470201010442";

const char RFC8410_ED25519_SEED_HEX[] =
    "d4ee72dbf913584ad5b6d8f1f769f8ad3afe7c28cbf1d4fbe097a88f44755842";
const char RFC8410_ED25519_PEM[] =
    "-----BEGIN PRIVATE KEY-----\n"
    "MC4CAQAwBQYDK2VwBCIEINTuctv5E1hK1bbY8fdp+K06/nwoy/HU++CXqI9EdVhC\n"
    "-----END PRIVATE KEY-----";

constexpr size_t PEM_LINE_LENGTH = 64;
constexpr size_t ED25519_DER_BYTES = 48;

Entropy::EntropyPool& Pool() {
    return g_state.entropyPool;
}

void FeedFullMicrophoneStartup() {
    Pool().SecureWipe();
    Pool().AddDataPoints(Tests::SamplePoints(EntropySource::Microphone,
                                             Tests::FIRST_FULL_CREDIT_SEED, 0,
                                             Entropy::STARTUP_SAMPLE_COUNT),
                         MICROPHONE_ONLY);
}

int AlgorithmIndex(int kind, const char* name) {
    const CSPRNG::KeyAlgorithmList list = CSPRNG::KeyAlgorithmsOf(kind);
    for (int i = 0; i < list.count; i++) {
        if (strcmp(list.algorithms[i].name, name) == 0)
            return i;
    }
    return -1;
}

OutputSettings KeySettings(int format, const char* algorithmName, int encoding) {
    OutputSettings settings;
    settings.outputFormat = format;
    const int kind = KeyKindOf(format);
    settings.keyAlgorithm[kind] = AlgorithmIndex(kind, algorithmName);
    settings.keyEncoding[kind] = encoding;
    return settings;
}

KeySpec Spec(CSPRNG::KeyValueRule rule, CSPRNG::PrivateKeyPem pem, int byteCount,
             int encoding, bool uppercase = false) {
    return {rule, pem, byteCount, encoding, uppercase};
}

KeySpec PlainSpec(size_t byteCount, int encoding, bool uppercase = false) {
    return Spec(CSPRNG::KEY_VALUE_ANY_BYTES, CSPRNG::PEM_NONE, static_cast<int>(byteCount),
                encoding, uppercase);
}

std::string KeyText(const std::vector<uint8_t>& bytes, const KeySpec& spec,
                    std::vector<uint8_t>& binaryValue, bool& outsideValidRange) {
    return TextOf(CSPRNG::GenerateKey(bytes, spec, outsideValidRange, binaryValue));
}

std::string KeyText(const std::vector<uint8_t>& bytes, const KeySpec& spec) {
    std::vector<uint8_t> binaryValue;
    bool outsideValidRange = false;
    return KeyText(bytes, spec, binaryValue, outsideValidRange);
}

bool AcceptsScalar(CSPRNG::KeyValueRule rule, const std::vector<uint8_t>& scalar) {
    std::vector<uint8_t> binaryValue;
    bool outsideValidRange = false;
    KeyText(scalar, Spec(rule, CSPRNG::PEM_NONE, static_cast<int>(scalar.size()),
                         KEY_ENCODING_HEX),
            binaryValue, outsideValidRange);
    return !outsideValidRange && binaryValue == scalar;
}

std::vector<uint8_t> MinusOne(std::vector<uint8_t> value) {
    for (size_t i = value.size(); i-- > 0;) {
        if (value[i]-- != 0)
            break;
    }
    return value;
}

std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (true) {
        const size_t end = text.find('\n', start);
        lines.push_back(text.substr(start, end == std::string::npos ? std::string::npos
                                                                    : end - start));
        if (end == std::string::npos)
            return lines;
        start = end + 1;
    }
}

bool HasOddParity(uint8_t value) {
    int ones = 0;
    for (int bit = 0; bit < 8; bit++)
        ones += (value >> bit) & 1;
    return ones % 2 == 1;
}

bool StartsWith(const std::vector<uint8_t>& bytes, size_t offset,
                const std::vector<uint8_t>& prefix) {
    return bytes.size() >= offset + prefix.size() &&
           std::equal(prefix.begin(), prefix.end(), bytes.begin() + offset);
}

size_t CountOf(const std::string& text, const std::string& part) {
    size_t count = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1))
        count++;
    return count;
}

}

TEST(KeyAlgorithmSizesMatchTheirStandards) {
    struct ExpectedSize {
        int kind;
        const char* name;
        int byteCount;
    };
    const ExpectedSize expectedSizes[] = {
        {KEY_KIND_SECRET_KEY, "AES-128", 16},
        {KEY_KIND_SECRET_KEY, "AES-192", 24},
        {KEY_KIND_SECRET_KEY, "AES-256", 32},
        {KEY_KIND_SECRET_KEY, "AES-SIV (AES-128)", 32},
        {KEY_KIND_SECRET_KEY, "AES-SIV (AES-256)", 64},
        {KEY_KIND_SECRET_KEY, "ChaCha20 / XChaCha20", 32},
        {KEY_KIND_SECRET_KEY, "Salsa20 / XSalsa20", 32},
        {KEY_KIND_SECRET_KEY, "SM4", 16},
        {KEY_KIND_SECRET_KEY, "HMAC-SHA-512", 64},
        {KEY_KIND_SECRET_KEY, "3DES (3 keys)", 24},
        {KEY_KIND_SECRET_KEY, "3DES (2 keys)", 16},
        {KEY_KIND_SECRET_KEY, "DES", 8},
        {KEY_KIND_NONCE, "AES-GCM", 12},
        {KEY_KIND_NONCE, "ChaCha20-Poly1305", 12},
        {KEY_KIND_NONCE, "XChaCha20-Poly1305", 24},
        {KEY_KIND_NONCE, "AES-CBC IV", 16},
        {KEY_KIND_NONCE, "Salsa20", 8},
        {KEY_KIND_NONCE, "XSalsa20 / NaCl secretbox", 24},
        {KEY_KIND_NONCE, "3DES / DES-CBC IV", 8},
        {KEY_KIND_PRIVATE_KEY, "Ed25519", 32},
        {KEY_KIND_PRIVATE_KEY, "X25519", 32},
        {KEY_KIND_PRIVATE_KEY, "P-256 (secp256r1)", 32},
        {KEY_KIND_PRIVATE_KEY, "P-384 (secp384r1)", 48},
        {KEY_KIND_PRIVATE_KEY, "P-521 (secp521r1)", 66},
        {KEY_KIND_PRIVATE_KEY, "ML-KEM seed", 64},
    };
    for (const ExpectedSize& expected : expectedSizes) {
        const int index = AlgorithmIndex(expected.kind, expected.name);
        CHECK(index >= 0);
        if (index >= 0)
            CHECK_EQ(CSPRNG::KeyAlgorithmsOf(expected.kind).algorithms[index].byteCount,
                     expected.byteCount);
    }

    for (int kind = 0; kind < KEY_KIND_COUNT; kind++) {
        const CSPRNG::KeyAlgorithmList list = CSPRNG::KeyAlgorithmsOf(kind);
        CHECK(list.count > 0);
        for (int i = 0; i < list.count; i++) {
            const CSPRNG::KeyAlgorithm& algorithm = list.algorithms[i];
            CHECK(algorithm.name && algorithm.group && algorithm.about);
            CHECK(algorithm.byteCount >= 0);
            CHECK(!(kind == KEY_KIND_PRIVATE_KEY && algorithm.HasCustomSize()));
        }
    }
}

TEST(KeyDefaultsAreAes256Gcm96AndEd25519Pem) {
    OutputSettings settings;
    settings.outputFormat = FORMAT_SECRET_KEY;
    CHECK_EQ(std::string(CSPRNG::SelectedKeyAlgorithm(settings).name), std::string("AES-256"));
    CHECK_EQ(CSPRNG::SelectedKeyEncoding(settings), int(KEY_ENCODING_HEX));
    settings.outputFormat = FORMAT_NONCE;
    CHECK_EQ(std::string(CSPRNG::SelectedKeyAlgorithm(settings).name), std::string("AES-GCM"));
    CHECK_EQ(CSPRNG::KeyByteCount(settings), 12);
    settings.outputFormat = FORMAT_PRIVATE_KEY;
    CHECK_EQ(std::string(CSPRNG::SelectedKeyAlgorithm(settings).name), std::string("Ed25519"));
    CHECK_EQ(CSPRNG::SelectedKeyEncoding(settings), int(KEY_ENCODING_PEM));
    CHECK(CSPRNG::KeyItemsSpanLines(settings));
}

TEST(KeyEncodingsFollowRfc4648) {
    const std::vector<uint8_t> foobar = BytesOf("foobar");
    CHECK_EQ(KeyText(foobar, PlainSpec(6, KEY_ENCODING_HEX)), std::string("666f6f626172"));
    CHECK_EQ(KeyText(foobar, PlainSpec(6, KEY_ENCODING_HEX, true)), std::string("666F6F626172"));
    CHECK_EQ(KeyText(foobar, PlainSpec(6, KEY_ENCODING_BASE64)), std::string("Zm9vYmFy"));
    CHECK_EQ(KeyText(BytesOf("fo"), PlainSpec(2, KEY_ENCODING_BASE64)), std::string("Zm8="));
    CHECK_EQ(KeyText(BytesOf("fo"), PlainSpec(2, KEY_ENCODING_BASE64URL)), std::string("Zm8"));

    const std::vector<uint8_t> urlUnsafe = {0xFB, 0xFF, 0xBF};
    CHECK_EQ(KeyText(urlUnsafe, PlainSpec(3, KEY_ENCODING_BASE64)), std::string("+/+/"));
    CHECK_EQ(KeyText(urlUnsafe, PlainSpec(3, KEY_ENCODING_BASE64URL)), std::string("-_-_"));
    CHECK_EQ(KeyText(urlUnsafe, PlainSpec(3, KEY_ENCODING_JWK)),
             std::string("{\"kty\":\"oct\",\"k\":\"-_-_\"}"));

    std::vector<uint8_t> binaryValue;
    bool outsideValidRange = true;
    KeyText(foobar, PlainSpec(6, KEY_ENCODING_JWK), binaryValue, outsideValidRange);
    CHECK(!outsideValidRange);
    CHECK(binaryValue == foobar);

    std::vector<uint8_t> longerInput = foobar;
    longerInput.push_back(0x00);
    CHECK_EQ(KeyText(longerInput, PlainSpec(6, KEY_ENCODING_HEX)), std::string("666f6f626172"));
    CHECK_THROWS(KeyText(BytesOf("fo"), PlainSpec(3, KEY_ENCODING_HEX)));
}

TEST(KeyEncodingsOnlyWhereTheyFit) {
    OutputSettings mlKem = KeySettings(FORMAT_PRIVATE_KEY, "ML-KEM seed", KEY_ENCODING_PEM);
    CHECK_EQ(CSPRNG::SelectedKeyEncoding(mlKem), int(KEY_ENCODING_HEX));
    CHECK(!CSPRNG::KeyItemsSpanLines(mlKem));
    mlKem.keyEncoding[KEY_KIND_PRIVATE_KEY] = KEY_ENCODING_JWK;
    CHECK_EQ(CSPRNG::SelectedKeyEncoding(mlKem), int(KEY_ENCODING_HEX));

    const OutputSettings nonceJwk = KeySettings(FORMAT_NONCE, "AES-GCM", KEY_ENCODING_JWK);
    CHECK_EQ(CSPRNG::SelectedKeyEncoding(nonceJwk), int(KEY_ENCODING_HEX));

    const OutputSettings secretJwk = KeySettings(FORMAT_SECRET_KEY, "AES-128", KEY_ENCODING_JWK);
    CHECK_EQ(CSPRNG::SelectedKeyEncoding(secretJwk), int(KEY_ENCODING_JWK));
    const OutputSettings secretPem = KeySettings(FORMAT_SECRET_KEY, "AES-128", KEY_ENCODING_PEM);
    CHECK_EQ(CSPRNG::SelectedKeyEncoding(secretPem), int(KEY_ENCODING_HEX));

    const OutputSettings p384 = KeySettings(FORMAT_PRIVATE_KEY, "P-384 (secp384r1)",
                                            KEY_ENCODING_BASE64URL);
    CHECK_EQ(CSPRNG::SelectedKeyEncoding(p384), int(KEY_ENCODING_BASE64URL));

    OutputSettings outOfRange = KeySettings(FORMAT_SECRET_KEY, "AES-256", 99);
    CHECK_EQ(CSPRNG::SelectedKeyEncoding(outOfRange), int(KEY_ENCODING_HEX));
    outOfRange.keyAlgorithm[KEY_KIND_SECRET_KEY] = 1000;
    CHECK(CSPRNG::SelectedKeyAlgorithm(outOfRange).HasCustomSize());
}

TEST(KeyCustomSizeIsClampedAndCounted) {
    OutputSettings settings = KeySettings(FORMAT_NONCE, "Custom size", KEY_ENCODING_HEX);
    settings.keyCustomByteCount[KEY_KIND_NONCE] = 5;
    CHECK_EQ(CSPRNG::KeyByteCount(settings), 5);
    CHECK_EQ(CSPRNG::KeyBits(CSPRNG::SelectedKeyAlgorithm(settings), 5), 40.0);
    settings.keyCustomByteCount[KEY_KIND_NONCE] = 0;
    CHECK_EQ(CSPRNG::KeyByteCount(settings), AppConfig::KEY_MIN_CUSTOM_BYTES);
    settings.keyCustomByteCount[KEY_KIND_NONCE] = AppConfig::KEY_MAX_CUSTOM_BYTES + 1;
    CHECK_EQ(CSPRNG::KeyByteCount(settings), AppConfig::KEY_MAX_CUSTOM_BYTES);
}

TEST(KeyBitsCountOnlyTheRandomPart) {
    const auto bitsOf = [](int format, const char* name) {
        const OutputSettings settings = KeySettings(format, name, KEY_ENCODING_HEX);
        return CSPRNG::KeyBits(CSPRNG::SelectedKeyAlgorithm(settings),
                               CSPRNG::KeyByteCount(settings));
    };
    CHECK_EQ(bitsOf(FORMAT_SECRET_KEY, "AES-256"), 256.0);
    CHECK_EQ(bitsOf(FORMAT_SECRET_KEY, "3DES (3 keys)"), 168.0);
    CHECK_EQ(bitsOf(FORMAT_SECRET_KEY, "3DES (2 keys)"), 112.0);
    CHECK_EQ(bitsOf(FORMAT_SECRET_KEY, "DES"), 56.0);
    CHECK_EQ(bitsOf(FORMAT_NONCE, "XChaCha20-Poly1305"), 192.0);
    CHECK_EQ(bitsOf(FORMAT_PRIVATE_KEY, "P-521 (secp521r1)"), 521.0);
    CHECK_EQ(bitsOf(FORMAT_PRIVATE_KEY, "ML-KEM seed"), 512.0);
}

TEST(DesKeysGetOddParityAndKeepTheirKeyBits) {
    const std::vector<uint8_t> bytes = Tests::RandomBytes(7, 24);
    std::vector<uint8_t> binaryValue;
    bool outsideValidRange = true;
    KeyText(bytes, Spec(CSPRNG::KEY_VALUE_DES_ODD_PARITY, CSPRNG::PEM_NONE, 24, KEY_ENCODING_HEX),
            binaryValue, outsideValidRange);
    CHECK(!outsideValidRange);
    CHECK_EQ(binaryValue.size(), size_t(24));
    for (size_t i = 0; i < binaryValue.size() && i < bytes.size(); i++) {
        CHECK(HasOddParity(binaryValue[i]));
        CHECK_EQ(binaryValue[i] & 0xFE, bytes[i] & 0xFE);
    }

    const std::vector<uint8_t> edgeBytes = {0x00, 0x01, 0xFE, 0xFF, 0x80, 0x10, 0x02, 0x03};
    CHECK_EQ(KeyText(edgeBytes, Spec(CSPRNG::KEY_VALUE_DES_ODD_PARITY, CSPRNG::PEM_NONE, 8,
                                     KEY_ENCODING_HEX)),
             std::string("0101fefe80100202"));
}

TEST(CurveScalarsAreDrawnFromOneToOrderMinusOne) {
    const std::vector<uint8_t> p256Order = HexToBytes(P256_ORDER_HEX);
    const std::vector<uint8_t> p384Order = HexToBytes(P384_ORDER_HEX);
    const std::vector<uint8_t> p521Order = HexToBytes(P521_ORDER_HEX);
    CHECK_EQ(p256Order.size(), size_t(32));
    CHECK_EQ(p384Order.size(), size_t(48));
    CHECK_EQ(p521Order.size(), size_t(66));
    CHECK(p256Order.front() & 0x80);
    CHECK(p384Order.front() & 0x80);
    CHECK_EQ(p521Order.front(), uint8_t(0x01));

    const struct {
        CSPRNG::KeyValueRule rule;
        const std::vector<uint8_t>& order;
    } curves[] = {
        {CSPRNG::KEY_VALUE_P256_SCALAR, p256Order},
        {CSPRNG::KEY_VALUE_P384_SCALAR, p384Order},
        {CSPRNG::KEY_VALUE_P521_SCALAR, p521Order},
    };
    for (const auto& curve : curves) {
        std::vector<uint8_t> one(curve.order.size(), 0);
        one.back() = 1;
        CHECK(AcceptsScalar(curve.rule, one));
        CHECK(AcceptsScalar(curve.rule, MinusOne(curve.order)));
        CHECK(!AcceptsScalar(curve.rule, curve.order));
        CHECK(!AcceptsScalar(curve.rule, std::vector<uint8_t>(curve.order.size(), 0)));
    }
    CHECK(!AcceptsScalar(CSPRNG::KEY_VALUE_P256_SCALAR, std::vector<uint8_t>(32, 0xFF)));
    CHECK(!AcceptsScalar(CSPRNG::KEY_VALUE_P384_SCALAR, std::vector<uint8_t>(48, 0xFF)));

    std::vector<uint8_t> binaryValue;
    bool outsideValidRange = false;
    const KeySpec p521Spec =
        Spec(CSPRNG::KEY_VALUE_P521_SCALAR, CSPRNG::PEM_NONE, 66, KEY_ENCODING_HEX);
    KeyText(std::vector<uint8_t>(66, 0xFF), p521Spec, binaryValue, outsideValidRange);
    CHECK(outsideValidRange);
    CHECK(binaryValue.empty());

    std::vector<uint8_t> topBitsSet(66, 0xFF);
    topBitsSet[0] = 0xFE;
    KeyText(topBitsSet, p521Spec, binaryValue, outsideValidRange);
    CHECK(!outsideValidRange);
    CHECK_EQ(binaryValue.size(), size_t(66));
    if (!binaryValue.empty())
        CHECK_EQ(binaryValue[0], uint8_t(0x00));

    CHECK_THROWS(KeyText(std::vector<uint8_t>(64, 1),
                         Spec(CSPRNG::KEY_VALUE_P521_SCALAR, CSPRNG::PEM_NONE, 64,
                              KEY_ENCODING_HEX)));
}

TEST(Ed25519PemMatchesRfc8410Example) {
    const std::vector<uint8_t> seed = HexToBytes(RFC8410_ED25519_SEED_HEX);
    std::vector<uint8_t> binaryValue;
    bool outsideValidRange = true;
    const std::string pem = KeyText(
        seed, Spec(CSPRNG::KEY_VALUE_ANY_BYTES, CSPRNG::PEM_ED25519, 32, KEY_ENCODING_PEM),
        binaryValue, outsideValidRange);
    CHECK(!outsideValidRange);
    CHECK_EQ(pem, std::string(RFC8410_ED25519_PEM));
    CHECK_EQ(binaryValue.size(), ED25519_DER_BYTES);
    CHECK(StartsWith(binaryValue, 0, HexToBytes(ED25519_PKCS8_PREFIX_HEX)));
    CHECK(StartsWith(binaryValue, binaryValue.size() - seed.size(), seed));
}

TEST(PrivateKeyPemHoldsPkcs8WithShortLines) {
    struct PemCase {
        CSPRNG::KeyValueRule rule;
        CSPRNG::PrivateKeyPem pem;
        int byteCount;
        const char* prefixHex;
        size_t derBytes;
    };
    const PemCase cases[] = {
        {CSPRNG::KEY_VALUE_ANY_BYTES, CSPRNG::PEM_X25519, 32, X25519_PKCS8_PREFIX_HEX, 48},
        {CSPRNG::KEY_VALUE_P256_SCALAR, CSPRNG::PEM_P256, 32, P256_PKCS8_PREFIX_HEX, 67},
        {CSPRNG::KEY_VALUE_P384_SCALAR, CSPRNG::PEM_P384, 48, P384_PKCS8_PREFIX_HEX, 80},
        {CSPRNG::KEY_VALUE_P521_SCALAR, CSPRNG::PEM_P521, 66, P521_PKCS8_PREFIX_HEX, 98},
    };
    for (const PemCase& pemCase : cases) {
        std::vector<uint8_t> scalar(static_cast<size_t>(pemCase.byteCount), 0x11);
        scalar[0] = 0x00;
        std::vector<uint8_t> binaryValue;
        bool outsideValidRange = true;
        const std::string pem = KeyText(
            scalar, Spec(pemCase.rule, pemCase.pem, pemCase.byteCount, KEY_ENCODING_PEM),
            binaryValue, outsideValidRange);
        CHECK(!outsideValidRange);
        CHECK_EQ(binaryValue.size(), pemCase.derBytes);
        CHECK(StartsWith(binaryValue, 0, HexToBytes(pemCase.prefixHex)));
        CHECK(StartsWith(binaryValue, binaryValue.size() - scalar.size(), scalar));

        const std::vector<std::string> lines = Lines(pem);
        CHECK(lines.size() >= 3);
        if (lines.size() < 3)
            continue;
        CHECK_EQ(lines.front(), std::string("-----BEGIN PRIVATE KEY-----"));
        CHECK_EQ(lines.back(), std::string("-----END PRIVATE KEY-----"));
        size_t base64Length = 0;
        for (size_t i = 1; i + 1 < lines.size(); i++) {
            CHECK(!lines[i].empty() && lines[i].size() <= PEM_LINE_LENGTH);
            base64Length += lines[i].size();
        }
        CHECK_EQ(base64Length, (pemCase.derBytes + 2) / 3 * 4);
    }

    CHECK_THROWS(KeyText(std::vector<uint8_t>(64, 1),
                         Spec(CSPRNG::KEY_VALUE_ANY_BYTES, CSPRNG::PEM_NONE, 64,
                              KEY_ENCODING_PEM)));
}

TEST(SecretKeysGenerateEndToEnd) {
    FeedFullMicrophoneStartup();
    OutputSettings settings = KeySettings(FORMAT_SECRET_KEY, "AES-128", KEY_ENCODING_HEX);
    settings.outputQuantity = 3;
    settings.numberListItems = true;

    const GenerationResult result = CSPRNG::GenerateOutput(MICROPHONE_ONLY, settings);
    CHECK(result.success);
    const std::string text(result.output.begin(),
                           std::find(result.output.begin(), result.output.end(), '\0'));
    const std::vector<std::string> lines = Lines(text);
    CHECK_EQ(lines.size(), size_t(3));
    CHECK_EQ(result.binaryOutput.size(), size_t(48));
    CHECK(result.joinedItemLengths.empty());
    for (size_t i = 0; i < lines.size() && result.binaryOutput.size() == 48; i++) {
        const std::string prefix = std::to_string(i + 1) + ". ";
        CHECK_EQ(lines[i].substr(0, prefix.size()), prefix);
        CHECK_EQ(lines[i].substr(prefix.size()),
                 Tests::BytesToHex(result.binaryOutput.data() + i * 16, 16));
    }
}

TEST(PrivateKeyPemGeneratesEndToEndAndExportsWhole) {
    FeedFullMicrophoneStartup();
    OutputSettings settings = KeySettings(FORMAT_PRIVATE_KEY, "Ed25519", KEY_ENCODING_PEM);
    settings.outputQuantity = 2;
    settings.numberListItems = true;
    settings.blankLineBetweenItems = true;

    const GenerationResult result = CSPRNG::GenerateOutput(MICROPHONE_ONLY, settings);
    CHECK(result.success);
    const std::string text(result.output.begin(),
                           std::find(result.output.begin(), result.output.end(), '\0'));
    CHECK_EQ(CountOf(text, "-----BEGIN PRIVATE KEY-----\n"), size_t(2));
    CHECK_EQ(CountOf(text, "-----END PRIVATE KEY-----\n\n-----BEGIN"), size_t(1));
    CHECK(text.find("1. ") == std::string::npos);
    CHECK_EQ(result.joinedItemLengths.size(), size_t(2));
    CHECK_EQ(result.joinedSeparatorLength, size_t(2));
    CHECK_EQ(result.binaryOutput.size(), 2 * ED25519_DER_BYTES);
    CHECK(StartsWith(result.binaryOutput, 0, HexToBytes(ED25519_PKCS8_PREFIX_HEX)));
    CHECK(StartsWith(result.binaryOutput, ED25519_DER_BYTES,
                     HexToBytes(ED25519_PKCS8_PREFIX_HEX)));

    GeneratedOutputDetails details;
    details.format = FORMAT_PRIVATE_KEY;
    details.type = "Private Key / Seed";
    details.joinedItemLengths = result.joinedItemLengths;
    details.joinedSeparatorLength = result.joinedSeparatorLength;
    const std::string json =
        TextOf(BuildOutputJson(details, "2026-12-10 12:00:00", text.data(), text.size()));
    CHECK_EQ(CountOf(json, "\"-----BEGIN PRIVATE KEY-----\\u000A"), size_t(2));
    CHECK_EQ(CountOf(json, "-----END PRIVATE KEY-----\""), size_t(2));
}

TEST(CurveKeysGenerateEndToEndBelowTheOrder) {
    FeedFullMicrophoneStartup();
    OutputSettings settings =
        KeySettings(FORMAT_PRIVATE_KEY, "P-521 (secp521r1)", KEY_ENCODING_BASE64);
    settings.outputQuantity = 4;

    const GenerationResult result = CSPRNG::GenerateOutput(MICROPHONE_ONLY, settings);
    CHECK(result.success);
    CHECK_EQ(result.binaryOutput.size(), size_t(4 * 66));
    const std::vector<uint8_t> order = HexToBytes(P521_ORDER_HEX);
    for (size_t key = 0; key * 66 < result.binaryOutput.size(); key++) {
        const auto keyStart = result.binaryOutput.begin() + key * 66;
        CHECK(*keyStart <= 0x01);
        CHECK(std::lexicographical_compare(keyStart, keyStart + 66, order.begin(), order.end()));
    }
}

TEST(KeySettingsAreExported) {
    const auto exportedSettings = []() {
        std::string exported;
        for (const OutputSetting& setting : CaptureOutputSettings())
            exported += setting.name + "=" + setting.value + ";";
        return exported;
    };
    const OutputSettings defaults;
    g_state.outputQuantity = 1;
    g_state.keyAlgorithm = defaults.keyAlgorithm;
    g_state.keyEncoding = defaults.keyEncoding;

    g_state.outputFormat = FORMAT_PRIVATE_KEY;
    g_state.keyAlgorithm[KEY_KIND_PRIVATE_KEY] =
        AlgorithmIndex(KEY_KIND_PRIVATE_KEY, "P-256 (secp256r1)");
    CHECK_EQ(exportedSettings(), std::string("quantity=1;algorithm=P-256 (secp256r1);bytes=32;"
                                             "encoding=PEM (PKCS#8);"));

    g_state.outputFormat = FORMAT_NONCE;
    g_state.keyHexUppercase = true;
    CHECK_EQ(exportedSettings(),
             std::string("quantity=1;algorithm=AES-GCM;bytes=12;encoding=Hex;uppercase=true;"));

    g_state.outputFormat = FORMAT_DECIMAL;
    g_state.keyAlgorithm = defaults.keyAlgorithm;
    g_state.keyHexUppercase = defaults.keyHexUppercase;
}
