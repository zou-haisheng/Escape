#pragma once

#include <cstdint>
#include <string>

namespace KeygenSDK {

    // Configuration for the Keygen Distribute update module.
    struct UpdateConfig {
        std::string host;            // empty means https://api.keygen.sh
        std::string accountId;
        std::string productId;       // product id or slug (optional but recommended)
        std::string currentVersion;  // semver, e.g. "1.0.9"
        std::string channel = "stable";
        std::string platform = "windows";
        std::string arch = "x64";
        std::string package;
        std::string licenseKey;      // Authorization: License <key> (optional for OPEN distribution)
        std::string publicKey;       // Ed25519 hex public key, for signature verification
        long timeoutSeconds = 15;
    };

    struct ArtifactInfo {
        std::string id;
        std::string filename;
        std::string filetype;
        std::uint64_t filesize{ 0 };
        std::string platform;
        std::string arch;
        std::string signature;       // Ed25519ph signature, base64 without padding
        std::string checksum;        // SHA-512 checksum, base64 without padding
    };

    struct ReleaseInfo {
        std::string id;
        std::string version;
        std::string name;
        std::string description;
        std::string channel;
        std::string tag;
        ArtifactInfo artifact;
    };

} // namespace KeygenSDK
