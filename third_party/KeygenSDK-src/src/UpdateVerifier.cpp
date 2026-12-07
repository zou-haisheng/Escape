#include "KeygenSDK/UpdateVerifier.h"

#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/params.h>
#include <openssl/sha.h>

#include <cctype>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace KeygenSDK {
namespace {

    using EvpPkeyPtr =
        std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;

    using EvpMdCtxPtr =
        std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;

    std::string lowerHex(const unsigned char* bytes, std::size_t n) {
        static const char* digits = "0123456789abcdef";
        std::string out;
        out.reserve(n * 2);
        for (std::size_t i = 0; i < n; ++i) {
            out.push_back(digits[bytes[i] >> 4]);
            out.push_back(digits[bytes[i] & 0x0f]);
        }
        return out;
    }

    bool decodeHex(std::string_view hex, std::vector<unsigned char>& out) {
        out.clear();
        if (hex.size() % 2 != 0) {
            return false;
        }

        const auto hexValue = [](char c) -> int {
            if (c >= '0' && c <= '9') {
                return c - '0';
            }
            if (c >= 'a' && c <= 'f') {
                return c - 'a' + 10;
            }
            if (c >= 'A' && c <= 'F') {
                return c - 'A' + 10;
            }
            return -1;
        };

        out.reserve(hex.size() / 2);

        for (std::size_t i = 0; i < hex.size(); i += 2) {
            const int high = hexValue(hex[i]);
            const int low = hexValue(hex[i + 1]);
            if (high < 0 || low < 0) {
                out.clear();
                return false;
            }
            out.push_back(
                static_cast<unsigned char>((high << 4) | low));
        }

        return true;
    }

    // Decodes base64 with or without trailing padding (Keygen emits no padding).
    bool base64Decode(std::string_view input, std::vector<unsigned char>& out) {
        out.clear();

        std::string compact;
        compact.reserve(input.size());
        for (const char ch : input) {
            if (!std::isspace(static_cast<unsigned char>(ch))) {
                compact.push_back(ch);
            }
        }
        if (compact.empty()) {
            return false;
        }

        while (compact.size() % 4 != 0) {
            compact.push_back('=');
        }

        out.resize((compact.size() / 4) * 3);

        const int decoded = EVP_DecodeBlock(
            out.data(),
            reinterpret_cast<const unsigned char*>(compact.data()),
            static_cast<int>(compact.size()));
        if (decoded < 0) {
            out.clear();
            return false;
        }

        std::size_t padding = 0;
        if (!compact.empty() && compact.back() == '=') {
            ++padding;
        }
        if (compact.size() >= 2 &&
            compact[compact.size() - 2] == '=') {
            ++padding;
        }

        if (static_cast<std::size_t>(decoded) < padding) {
            out.clear();
            return false;
        }

        out.resize(static_cast<std::size_t>(decoded) - padding);
        return true;
    }

    std::string base64EncodeNoPad(
        const unsigned char* bytes,
        std::size_t n) {

        if (n == 0) {
            return {};
        }

        // EVP_EncodeBlock writes 4 * ceil(n / 3) chars plus a trailing NUL,
        // so reserve one extra byte for the terminator.
        std::vector<unsigned char> out(((n + 2) / 3) * 4 + 1);

        const int encoded = EVP_EncodeBlock(
            out.data(), bytes, static_cast<int>(n));
        if (encoded < 0) {
            return {};
        }

        std::string result(
            reinterpret_cast<const char*>(out.data()),
            static_cast<std::size_t>(encoded));

        while (!result.empty() && result.back() == '=') {
            result.pop_back();
        }
        return result;
    }

    bool readFile(
        const std::filesystem::path& file,
        std::vector<unsigned char>& out) {

        std::ifstream in(file, std::ios::binary);
        if (!in.is_open()) {
            return false;
        }

        out.assign(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>());

        return true;
    }

    bool verifyEd25519ph(
        std::string_view publicKeyHex,
        std::string_view signatureB64,
        const std::vector<unsigned char>& message) {

        std::vector<unsigned char> publicKeyBytes;
        if (!decodeHex(publicKeyHex, publicKeyBytes) ||
            publicKeyBytes.size() != 32) {
            return false;
        }

        std::vector<unsigned char> signatureBytes;
        if (!base64Decode(signatureB64, signatureBytes) ||
            signatureBytes.size() != 64) {
            return false;
        }

        EvpPkeyPtr publicKey(
            EVP_PKEY_new_raw_public_key(
                EVP_PKEY_ED25519,
                nullptr,
                publicKeyBytes.data(),
                publicKeyBytes.size()),
            EVP_PKEY_free);

        if (!publicKey) {
            return false;
        }

        EvpMdCtxPtr context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
        if (!context) {
            return false;
        }

        // Select the Ed25519ph (HashEdDSA) instance. The digest must be NULL;
        // OpenSSL then performs the SHA-512 prehash (with the dom2 prefix).
        char instance[] = "Ed25519ph";
        OSSL_PARAM params[] = {
            OSSL_PARAM_utf8_string(
                OSSL_SIGNATURE_PARAM_INSTANCE, instance, sizeof(instance)),
            OSSL_PARAM_END
        };

        if (EVP_DigestVerifyInit_ex(
                context.get(),
                nullptr,
                nullptr,
                nullptr,
                nullptr,
                publicKey.get(),
                params) != 1) {
            return false;
        }

        return EVP_DigestVerify(
            context.get(),
            signatureBytes.data(),
            signatureBytes.size(),
            message.data(),
            message.size()) == 1;
    }

    std::string sha256Hex(const std::vector<unsigned char>& bytes) {
        unsigned char digest[SHA256_DIGEST_LENGTH]{};
        SHA256(bytes.data(), bytes.size(), digest);
        return lowerHex(digest, SHA256_DIGEST_LENGTH);
    }

    std::vector<unsigned char> sha512(
        const std::vector<unsigned char>& bytes) {

        std::vector<unsigned char> digest(SHA512_DIGEST_LENGTH);
        SHA512(bytes.data(), bytes.size(), digest.data());
        return digest;
    }

} // namespace

    std::string UpdateVerifier::sha256File(
        const std::filesystem::path& file) {

        std::vector<unsigned char> bytes;
        if (!readFile(file, bytes)) {
            return {};
        }
        return sha256Hex(bytes);
    }

    std::string UpdateVerifier::sha512FileBase64(
        const std::filesystem::path& file) {

        std::vector<unsigned char> bytes;
        if (!readFile(file, bytes)) {
            return {};
        }
        const auto digest = sha512(bytes);
        return base64EncodeNoPad(digest.data(), digest.size());
    }

    Result UpdateVerifier::verifyArtifact(
        const std::filesystem::path& file,
        const ArtifactInfo& artifact,
        std::string_view publicKeyHex) {

        std::vector<unsigned char> bytes;
        if (!readFile(file, bytes)) {
            return Result::failure(
                ErrorCode::UpdateWriteFailed,
                "Failed to read the downloaded artifact file.");
        }

        if (!artifact.signature.empty()) {
            if (publicKeyHex.empty()) {
                return Result::failure(
                    ErrorCode::UpdateVerificationConfigError,
                    "A public key is required to verify the artifact signature.");
            }

            if (!verifyEd25519ph(publicKeyHex, artifact.signature, bytes)) {
                return Result::failure(
                    ErrorCode::UpdateSignatureInvalid,
                    "Artifact signature verification failed.");
            }
        }

        if (!artifact.checksum.empty()) {
            const auto digest = sha512(bytes);
            const std::string actual =
                base64EncodeNoPad(digest.data(), digest.size());

            if (actual != artifact.checksum) {
                return Result::failure(
                    ErrorCode::UpdateIntegrityMismatch,
                    "Artifact SHA-512 checksum does not match.");
            }
        }

        return Result::successResult(
            "Artifact integrity and signature verified.");
    }

} // namespace KeygenSDK
