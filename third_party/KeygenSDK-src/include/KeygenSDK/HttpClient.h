#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "KeygenSDK/Error.h"

namespace KeygenSDK {
    using HttpHeaders = std::vector<std::string>;

    struct HttpResponse {
        long statusCode{ 0 };
        std::string body;
    };

    struct DownloadProgress {
        std::uint64_t downloadedBytes{ 0 };
        std::uint64_t totalBytes{ 0 };
    };

    using DownloadProgressCallback =
        std::function<void(const DownloadProgress&)>;

    class IHttpClient {
        public:
            virtual ~IHttpClient() = default;

            [[nodiscard]] virtual Result get(
                std::string_view url,
                HttpResponse& response) const = 0;

            // GET with custom headers. Default impl only supports the header-less case;
            // implementations that can send headers override this.
            [[nodiscard]] virtual Result get(
                std::string_view url,
                HttpResponse& response,
                const HttpHeaders& headers) const {

                if (headers.empty()) {
                    return get(url, response);
                }
                return Result::failure(
                    ErrorCode::InvalidConfiguration,
                    "This HTTP client does not support GET with headers.");
            }

            [[nodiscard]] virtual Result post(
                std::string_view url,
                std::string_view body,
                HttpResponse& response,
                const HttpHeaders& headers = {}) const = 0;

            [[nodiscard]] virtual Result deleteResource(
                std::string_view url,
                HttpResponse& response,
                const HttpHeaders& headers = {}) const = 0;

            // Streams `url` to `destination`. Implementations that support streaming
            // override this; the default reports it as unsupported. `shouldCancel` may
            // be empty (never cancels); otherwise it is polled between chunks.
            [[nodiscard]] virtual Result download(
                std::string_view url,
                const HttpHeaders& headers,
                const std::filesystem::path& destination,
                const DownloadProgressCallback& onProgress,
                const std::function<bool()>& shouldCancel = {}) const {

                (void)url;
                (void)headers;
                (void)destination;
                (void)onProgress;
                (void)shouldCancel;
                return Result::failure(
                    ErrorCode::InvalidConfiguration,
                    "This HTTP client does not support streaming download.");
            }
    };
} // namespace KeygenSDK
