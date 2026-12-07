#include "KeygenSDK/WinHttpClient.h"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>

namespace KeygenSDK {
namespace {

    bool splitUrl(std::string_view url, std::wstring& host, WORD& port, std::wstring& path) {
        if (url.rfind("https://", 0) != 0) {
            return false;
        }

        std::string_view rest = url.substr(8);
        const size_t slash = rest.find('/');
        std::string_view authority = rest.substr(0, slash);
        path = slash == std::string_view::npos
            ? L"/"
            : std::wstring(rest.substr(slash).begin(), rest.substr(slash).end());

        const size_t colon = authority.rfind(':');
        if (colon != std::string_view::npos) {
            host.assign(authority.substr(0, colon).begin(), authority.substr(0, colon).end());
            port = static_cast<WORD>(std::strtoul(
                std::string(authority.substr(colon + 1)).c_str(), nullptr, 10));
        } else {
            host.assign(authority.begin(), authority.end());
            port = 443;
        }

        return !host.empty();
    }

    std::wstring utf8ToWide(std::string_view u) {
        if (u.empty()) {
            return {};
        }
        const int n = MultiByteToWideChar(CP_UTF8, 0, u.data(), static_cast<int>(u.size()), nullptr, 0);
        if (n <= 0) {
            return {};
        }
        std::wstring w(static_cast<size_t>(n), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, u.data(), static_cast<int>(u.size()), w.data(), n);
        return w;
    }

    std::string wideToUtf8(std::wstring_view w) {
        if (w.empty()) {
            return {};
        }
        const int n = WideCharToMultiByte(
            CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
            nullptr, 0, nullptr, nullptr);
        if (n <= 0) {
            return {};
        }
        std::string s(static_cast<size_t>(n), '\0');
        WideCharToMultiByte(
            CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
            s.data(), n, nullptr, nullptr);
        return s;
    }

    void stripHeader(HttpHeaders& headers, const std::string& name) {
        const std::string prefix = name + ":";
        headers.erase(
            std::remove_if(
                headers.begin(),
                headers.end(),
                [&](const std::string& h) {
                    return h.size() >= prefix.size() &&
                        h.compare(0, prefix.size(), prefix) == 0;
                }),
            headers.end());
    }

    std::wstring queryHeaderWide(HINTERNET request, DWORD query) {
        DWORD size = 0;
        if (!WinHttpQueryHeaders(
                request,
                query,
                WINHTTP_HEADER_NAME_BY_INDEX,
                WINHTTP_NO_OUTPUT_BUFFER,
                &size,
                WINHTTP_NO_HEADER_INDEX) &&
            GetLastError() == ERROR_INSUFFICIENT_BUFFER) {

            std::wstring value(size / sizeof(wchar_t), L'\0');
            if (WinHttpQueryHeaders(
                    request,
                    query,
                    WINHTTP_HEADER_NAME_BY_INDEX,
                    value.data(),
                    &size,
                    WINHTTP_NO_HEADER_INDEX)) {

                while (!value.empty() && value.back() == L'\0') {
                    value.pop_back();
                }
                return value;
            }
        }
        return {};
    }

    std::uint64_t queryContentLength(HINTERNET request) {
        DWORD value = 0;
        DWORD size = sizeof(value);
        if (WinHttpQueryHeaders(
                request,
                WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &value,
                &size,
                WINHTTP_NO_HEADER_INDEX)) {

            return static_cast<std::uint64_t>(value);
        }
        return 0;
    }

} // namespace

class WinHttpClient::Impl {
public:
    explicit Impl(long timeoutSeconds)
        : timeoutMs_(timeoutSeconds > 0 ? timeoutSeconds * 1000 : 15000) {
        session_ = WinHttpOpen(
            L"KeygenSDK/1.1",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
    }

    ~Impl() {
        if (session_) {
            WinHttpCloseHandle(session_);
        }
    }

    Result perform(
        const char* method,
        std::string_view url,
        std::string_view body,
        bool hasBody,
        const HttpHeaders& headers,
        HttpResponse& response) const {

        if (!session_) {
            return Result::failure(ErrorCode::NetworkError, "WinHttpOpen failed.");
        }

        std::wstring host;
        WORD port = 443;
        std::wstring path;
        if (!splitUrl(url, host, port, path)) {
            return Result::failure(ErrorCode::InvalidConfiguration, "URL must be HTTPS.");
        }

        const HINTERNET connect = WinHttpConnect(session_, host.c_str(), port, 0);
        if (!connect) {
            return Result::failure(ErrorCode::NetworkError, "WinHttpConnect failed.");
        }

        const HINTERNET request = WinHttpOpenRequest(
            connect,
            utf8ToWide(method).c_str(),
            path.c_str(),
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE);

        if (!request) {
            WinHttpCloseHandle(connect);
            return Result::failure(ErrorCode::NetworkError, "WinHttpOpenRequest failed.");
        }

        WinHttpSetTimeouts(request, timeoutMs_, timeoutMs_, timeoutMs_, timeoutMs_);

        std::string headerBlock;
        for (const auto& h : headers) {
            headerBlock += h;
            headerBlock += "\r\n";
        }
        const std::wstring headersWide = utf8ToWide(headerBlock);

        const BOOL sent = WinHttpSendRequest(
            request,
            headersWide.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headersWide.c_str(),
            headersWide.empty() ? 0 : static_cast<DWORD>(-1),
            (hasBody && !body.empty()) ? const_cast<char*>(body.data()) : WINHTTP_NO_REQUEST_DATA,
            hasBody ? static_cast<DWORD>(body.size()) : 0,
            hasBody ? static_cast<DWORD>(body.size()) : 0,
            0);

        if (!sent) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            return Result::failure(ErrorCode::NetworkError, "WinHttpSendRequest failed.");
        }

        if (!WinHttpReceiveResponse(request, nullptr)) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            return Result::failure(ErrorCode::NetworkError, "WinHttpReceiveResponse failed.");
        }

        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        WinHttpQueryHeaders(
            request,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &status,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX);

        response = {};
        response.statusCode = static_cast<long>(status);

        std::string bodyText;
        char buffer[4096];
        DWORD read = 0;
        while (WinHttpReadData(request, buffer, sizeof(buffer), &read) && read > 0) {
            bodyText.append(buffer, read);
        }
        response.body = std::move(bodyText);

        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        return Result::successResult();
    }

    Result download(
        std::string_view url,
        const HttpHeaders& headers,
        const std::filesystem::path& destination,
        const DownloadProgressCallback& onProgress,
        const std::function<bool()>& shouldCancel) const {

        if (!session_) {
            return Result::failure(ErrorCode::NetworkError, "WinHttpOpen failed.");
        }

        const std::filesystem::path tempPath =
            std::filesystem::path(destination.string() + ".part");

        std::string currentUrl = std::string(url);
        HttpHeaders currentHeaders = headers;
        std::string previousHost;

        constexpr int maxRedirects = 10;

        for (int redirect = 0; redirect <= maxRedirects; ++redirect) {
            std::wstring host;
            WORD port = 443;
            std::wstring path;
            if (!splitUrl(currentUrl, host, port, path)) {
                return Result::failure(
                    ErrorCode::InvalidConfiguration, "URL must be HTTPS.");
            }

            const std::string thisHost = wideToUtf8(host);

            // Never leak the Authorization header across origins
            // (api.keygen.sh -> object storage redirect).
            if (!previousHost.empty() && previousHost != thisHost) {
                stripHeader(currentHeaders, "Authorization");
            }
            previousHost = thisHost;

            const HINTERNET connect =
                WinHttpConnect(session_, host.c_str(), port, 0);
            if (!connect) {
                return Result::failure(
                    ErrorCode::NetworkError, "WinHttpConnect failed.");
            }

            const HINTERNET request = WinHttpOpenRequest(
                connect,
                L"GET",
                path.c_str(),
                nullptr,
                WINHTTP_NO_REFERER,
                WINHTTP_DEFAULT_ACCEPT_TYPES,
                WINHTTP_FLAG_SECURE);

            if (!request) {
                WinHttpCloseHandle(connect);
                return Result::failure(
                    ErrorCode::NetworkError, "WinHttpOpenRequest failed.");
            }

            WinHttpSetTimeouts(
                request, timeoutMs_, timeoutMs_, timeoutMs_, timeoutMs_);

            std::string headerBlock;
            for (const auto& h : currentHeaders) {
                headerBlock += h;
                headerBlock += "\r\n";
            }
            const std::wstring headersWide = utf8ToWide(headerBlock);

            if (!WinHttpSendRequest(
                    request,
                    headersWide.empty()
                        ? WINHTTP_NO_ADDITIONAL_HEADERS
                        : headersWide.c_str(),
                    headersWide.empty() ? 0 : static_cast<DWORD>(-1),
                    WINHTTP_NO_REQUEST_DATA,
                    0,
                    0,
                    0)) {

                WinHttpCloseHandle(request);
                WinHttpCloseHandle(connect);
                return Result::failure(
                    ErrorCode::NetworkError, "WinHttpSendRequest failed.");
            }

            if (!WinHttpReceiveResponse(request, nullptr)) {
                WinHttpCloseHandle(request);
                WinHttpCloseHandle(connect);
                return Result::failure(
                    ErrorCode::NetworkError, "WinHttpReceiveResponse failed.");
            }

            DWORD status = 0;
            DWORD statusSize = sizeof(status);
            WinHttpQueryHeaders(
                request,
                WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &status,
                &statusSize,
                WINHTTP_NO_HEADER_INDEX);

            if (status == 301 || status == 302 || status == 303 ||
                status == 307 || status == 308) {

                const std::wstring location =
                    queryHeaderWide(request, WINHTTP_QUERY_LOCATION);

                WinHttpCloseHandle(request);
                WinHttpCloseHandle(connect);

                if (location.empty()) {
                    return Result::failure(
                        ErrorCode::InvalidResponse,
                        "Redirect response is missing a Location header.");
                }
                currentUrl = wideToUtf8(location);
                continue;
            }

            if (status < 200 || status >= 300) {
                WinHttpCloseHandle(request);
                WinHttpCloseHandle(connect);
                return Result::failure(
                    ErrorCode::ServerError,
                    "Keygen server returned HTTP " +
                        std::to_string(status) + ".");
            }

            const Result streamResult =
                streamToFile(request, tempPath, onProgress, shouldCancel);

            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);

            if (!streamResult.ok) {
                return streamResult;
            }

            // Atomic publish: replace any existing destination.
            std::error_code ec;
            std::filesystem::remove(destination, ec);
            ec.clear();
            std::filesystem::rename(tempPath, destination, ec);

            if (ec) {
                std::filesystem::remove(tempPath, ec);
                return Result::failure(
                    ErrorCode::UpdateWriteFailed,
                    "Failed to finalize the downloaded file.");
            }

            return Result::successResult("Download complete.");
        }

        return Result::failure(
            ErrorCode::NetworkError,
            "Too many redirects while downloading.");
    }

private:
    Result streamToFile(
        HINTERNET request,
        const std::filesystem::path& tempPath,
        const DownloadProgressCallback& onProgress,
        const std::function<bool()>& shouldCancel) const {

        std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) {
            return Result::failure(
                ErrorCode::UpdateWriteFailed,
                "Failed to create the download file.");
        }

        const std::uint64_t total = queryContentLength(request);
        std::uint64_t downloaded = 0;

        char buffer[64 * 1024];

        while (true) {
            if (shouldCancel && shouldCancel()) {
                file.close();
                std::error_code ec;
                std::filesystem::remove(tempPath, ec);
                return Result::failure(
                    ErrorCode::UpdateCancelled,
                    "Download cancelled.");
            }

            DWORD read = 0;
            if (!WinHttpReadData(
                    request, buffer, sizeof(buffer), &read)) {

                // Network interruption or a prematurely closed connection.
                file.close();
                std::error_code ec;
                std::filesystem::remove(tempPath, ec);
                return Result::failure(
                    ErrorCode::NetworkError,
                    "Failed to read download data.");
            }

            if (read == 0) {
                break;  // end of response body
            }

            file.write(buffer, static_cast<std::streamsize>(read));
            if (!file) {
                file.close();
                std::error_code ec;
                std::filesystem::remove(tempPath, ec);
                return Result::failure(
                    ErrorCode::UpdateWriteFailed,
                    "Failed to write downloaded data to disk.");
            }

            downloaded += read;
            if (onProgress) {
                onProgress({downloaded, total});
            }
        }

        file.close();
        if (!file) {
            std::error_code ec;
            std::filesystem::remove(tempPath, ec);
            return Result::failure(
                ErrorCode::UpdateWriteFailed,
                "Failed to flush downloaded data to disk.");
        }

        if (shouldCancel && shouldCancel()) {
            std::error_code ec;
            std::filesystem::remove(tempPath, ec);
            return Result::failure(
                ErrorCode::UpdateCancelled,
                "Download cancelled.");
        }

        if (total > 0 && downloaded != total) {
            std::error_code ec;
            std::filesystem::remove(tempPath, ec);
            return Result::failure(
                ErrorCode::NetworkError,
                "Downloaded size does not match the expected size.");
        }

        return Result::successResult();
    }

    HINTERNET session_ = nullptr;
    DWORD timeoutMs_ = 15000;
};

WinHttpClient::WinHttpClient(long timeoutSeconds)
    : impl_(new Impl(timeoutSeconds)) {}

WinHttpClient::~WinHttpClient() {
    delete impl_;
}

Result WinHttpClient::get(std::string_view url, HttpResponse& response) const {
    return impl_->perform("GET", url, {}, false, {}, response);
}

Result WinHttpClient::get(
    std::string_view url,
    HttpResponse& response,
    const HttpHeaders& headers) const {

    return impl_->perform("GET", url, {}, false, headers, response);
}

Result WinHttpClient::post(
    std::string_view url,
    std::string_view body,
    HttpResponse& response,
    const HttpHeaders& headers) const {

    HttpHeaders all;
    all.emplace_back("Content-Type: application/vnd.api+json");
    all.emplace_back("Accept: application/vnd.api+json");
    for (const auto& h : headers) {
        all.emplace_back(h);
    }
    return impl_->perform("POST", url, body, true, all, response);
}

Result WinHttpClient::deleteResource(
    std::string_view url,
    HttpResponse& response,
    const HttpHeaders& headers) const {

    HttpHeaders all;
    all.emplace_back("Content-Type: application/vnd.api+json");
    all.emplace_back("Accept: application/vnd.api+json");
    for (const auto& h : headers) {
        all.emplace_back(h);
    }
    return impl_->perform("DELETE", url, {}, false, all, response);
}

Result WinHttpClient::download(
    std::string_view url,
    const HttpHeaders& headers,
    const std::filesystem::path& destination,
    const DownloadProgressCallback& onProgress,
    const std::function<bool()>& shouldCancel) const {

    return impl_->download(url, headers, destination, onProgress, shouldCancel);
}

} // namespace KeygenSDK
