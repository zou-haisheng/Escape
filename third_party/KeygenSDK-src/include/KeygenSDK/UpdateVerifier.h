#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "KeygenSDK/Error.h"
#include "KeygenSDK/UpdateTypes.h"

namespace KeygenSDK {

    class UpdateVerifier {
    public:
        // Verifies the artifact file's Ed25519ph signature (and SHA-512 checksum when
        // present) against the trusted public key. Returns UpdateSignatureInvalid,
        // UpdateIntegrityMismatch, or UpdateVerificationConfigError on failure.
        [[nodiscard]] static Result verifyArtifact(
            const std::filesystem::path& file,
            const ArtifactInfo& artifact,
            std::string_view publicKeyHex);

        // Computes the SHA-256 hex digest (lowercase) of a file. Empty on read failure.
        [[nodiscard]] static std::string sha256File(
            const std::filesystem::path& file);

        // Computes the SHA-512 checksum of a file, base64-encoded without padding.
        // Empty on read failure.
        [[nodiscard]] static std::string sha512FileBase64(
            const std::filesystem::path& file);
    };

} // namespace KeygenSDK
