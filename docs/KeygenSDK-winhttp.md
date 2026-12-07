# KeygenSDK：用 WinHTTP 替换 libcurl 传输

> 背景：Escape 的 `EscapeUpdater.lib` 里静态内置了 **curl 7.43.0（2015）**，其 schannel TLS 无法与现代
> 服务器握手，导致激活时 `validate-key` 失败 → 客户端提示「网络连接失败」。
> 本改动把 KeygenSDK 的 HTTP 传输从 libcurl 换成 Windows 原生的 **WinHTTP**，彻底绕开 curl，且不再需要 libcurl/zlib 依赖。
> 已在工作区副本 + 真实服务器验证通过（见第 3 节）。

---

## 1. 新增两个文件

### 1.1 `include/KeygenSDK/WinHttpClient.h`

```cpp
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

        [[nodiscard]] Result post(
            std::string_view url,
            std::string_view body,
            HttpResponse& response,
            const HttpHeaders& headers = {}) const override;

        [[nodiscard]] Result deleteResource(
            std::string_view url,
            HttpResponse& response,
            const HttpHeaders& headers = {}) const override;

    private:
        class Impl;
        Impl* impl_;
    };

} // namespace KeygenSDK
```

### 1.2 `src/WinHttpClient.cpp`

```cpp
#include "KeygenSDK/WinHttpClient.h"

#include <windows.h>
#include <winhttp.h>

#include <cstdlib>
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

private:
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

} // namespace KeygenSDK
```

---

## 2. 修改既有文件

### 2.1 `src/Client.cpp`（2 处）

```diff
- #include "KeygenSDK/HttpClient.h"
+ #include "KeygenSDK/WinHttpClient.h"
```

```diff
-         HttpClient http_;
+         WinHttpClient http_;
```

（`IHttpClient* httpClient_;` 保持不变，测试注入 FakeHttpClient 的那两个构造函数也不变。）

### 2.2 `CMakeLists.txt`（3 处）

```diff
- find_package(CURL REQUIRED)
  find_package(nlohmann_json CONFIG REQUIRED)
  find_package(OpenSSL REQUIRED)
```

```diff
-     src/HttpClient.cpp
+     src/WinHttpClient.cpp
```

```diff
      PRIVATE
-         CURL::libcurl
+         winhttp
          nlohmann_json::nlohmann_json
          OpenSSL::Crypto
          Crypt32
```

### 2.3 `cmake/KeygenSDKConfig.cmake.in`

```diff
- find_dependency(CURL)
  find_dependency(nlohmann_json)
  find_dependency(OpenSSL)
```

### 2.4 `vcpkg.json`

删除 `"curl"` 这一项（现在只剩 `nlohmann-json` 和 `openssl`）。

### 2.5 可选清理

`src/HttpClient.cpp` 和 `include/KeygenSDK/HttpClient.h` 里的 curl `HttpClient` 类已不再使用，可删除；
`HttpClient.h` 里保留 `IHttpClient` / `HttpResponse` / `HttpHeaders`（WinHttpClient 依赖它们）。

---

## 3. 验证结果（真实服务器 `https://license.staredium.online`）

`validateOnline`（keycheck）：

```
validateOnline: ok=1 err=0(none) msg=License is valid; machine activation required.
```

完整链路（renewcheck：`activate → renew → verifyOffline → deactivate`）：

```
[1] activate:       ok  msg=Machine activation succeeded.
[2] renew:          ok  msg=Machine file renewed successfully.
[3] verifyOffline:  ok  msg=Offline machine file verification succeeded.
                    machine_file_expiry=2027-01-02T05:12:53.423Z
[4] deactivate:     ok  msg=Machine deactivation succeeded.
```

说明：WinHTTP 的 POST（validate-key / 建机 / check-out，含 JSON 请求体与 `Authorization: License …` 头）
和 DELETE（停用）都验证通过；离线 Ed25519+AES 校验仍走 OpenSSL（`libcrypto`），不受影响。

---

## 4. Escape 侧对应改动（已完成，供参考）

`Escape.vcxproj` 的 `Release|Win32`：

- `AdditionalDependencies` 从 `…libcurl.lib;z.lib;…` 改为 `…winhttp.lib;…`（保留 `KeygenSDK.lib;libcrypto.lib;crypt32.lib;bcrypt.lib`）；
- 运行库只剩 `libcrypto-3.dll` 一个额外 DLL（`libcurl.dll/z.dll` 都不再需要）。
