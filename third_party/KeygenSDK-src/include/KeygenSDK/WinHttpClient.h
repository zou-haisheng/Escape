#pragma once

#include "KeygenSDK/HttpClient.h"

namespace KeygenSDK {

    // Windows-only HTTP client backed by WinHTTP (no external TLS dependency).
    class WinHttpClient : public IHttpClient {
    public:
        explicit WinHttpClient(long timeoutSeconds = 15);
        ~WinHttpClient() override;

        WinHttpClient(const WinHttpClient&) = delete;
        WinHttpClient& operator=(const WinHttpClient&) = delete;
        WinHttpClient(WinHttpClient&&) = delete;
        WinHttpClient& operator=(WinHttpClient&&) = delete;

        [[nodiscard]] Result get(
            std::string_view url,
            HttpResponse& response) const override;

        [[nodiscard]] Result get(
            std::string_view url,
            HttpResponse& response,
            const HttpHeaders& headers) const override;

        [[nodiscard]] Result post(
            std::string_view url,
            std::string_view body,
            HttpResponse& response,
            const HttpHeaders& headers = {}) const override;

        [[nodiscard]] Result deleteResource(
            std::string_view url,
            HttpResponse& response,
            const HttpHeaders& headers = {}) const override;

        [[nodiscard]] Result download(
            std::string_view url,
            const HttpHeaders& headers,
            const std::filesystem::path& destination,
            const DownloadProgressCallback& onProgress,
            const std::function<bool()>& shouldCancel) const override;

    private:
        class Impl;
        Impl* impl_;
    };

} // namespace KeygenSDK
