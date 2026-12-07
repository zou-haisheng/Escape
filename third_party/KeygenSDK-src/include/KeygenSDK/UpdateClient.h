#pragma once

#include <atomic>
#include <filesystem>
#include <memory>

#include "KeygenSDK/Error.h"
#include "KeygenSDK/HttpClient.h"
#include "KeygenSDK/UpdateTypes.h"

namespace KeygenSDK {

    class IHttpClient;

    // Client for Keygen Distribute software updates. Kept independent from the
    // license-management `Client`; it only shares the HTTP infrastructure.
    class UpdateClient {
        public:
            explicit UpdateClient(UpdateConfig config);
            UpdateClient(UpdateConfig config, IHttpClient& httpClient);
            ~UpdateClient();

            UpdateClient(const UpdateClient&) = delete;
            UpdateClient& operator=(const UpdateClient&) = delete;
            UpdateClient(UpdateClient&&) noexcept;
            UpdateClient& operator=(UpdateClient&&) noexcept;

            // Queries Keygen Distribute for the latest upgrade in `config.channel`.
            // Returns ErrorCode::NoUpdateAvailable when already up to date.
            [[nodiscard]] Result checkForUpdate(ReleaseInfo& release);

            // Downloads the release's artifact to `destination` (writes to a temporary
            // file, then renames on success). `onProgress` is optional and
            // `shouldCancel` may be empty (never cancels).
            [[nodiscard]] Result downloadUpdate(
                const ReleaseInfo& release,
                const std::filesystem::path& destination,
                const DownloadProgressCallback& onProgress = {},
                const std::function<bool()>& shouldCancel = {});

            // Verifies the downloaded file's Ed25519ph signature and SHA-512 checksum
            // against the configured public key.
            [[nodiscard]] Result verifyArtifact(
                const std::filesystem::path& file,
                const ReleaseInfo& release);

        private:
            class Impl;
            Impl* impl_;

            friend class UpdateClientTestAccess;
    };

} // namespace KeygenSDK
