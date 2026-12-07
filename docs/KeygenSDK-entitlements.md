# KeygenSDK：license entitlements（权益）支持

> 目的：让客户端能读取许可证绑定的 **entitlement 码**（如 `pro`），从而区分基础版/Pro 版权益。
> 权益来自 `GET /v1/accounts/{accountId}/licenses/{licenseId}/entitlements`（需 `Authorization: License <key>` 头），
> 返回 `data[].attributes.code` 数组。本改动：拉取 + 持久化（schema v3→v4）+ 暴露 C/C++ API。

---

## 1. `include/KeygenSDK/HttpClient.h`（IHttpClient 增加带头的 GET）

```diff
             [[nodiscard]] virtual Result get(
                 std::string_view url,
                 HttpResponse& response) const = 0;
+
+            // GET with custom headers. Default impl only supports the header-less case;
+            // implementations that can send headers override this.
+            [[nodiscard]] virtual Result get(
+                std::string_view url,
+                HttpResponse& response,
+                const HttpHeaders& headers) const {
+
+                if (headers.empty()) {
+                    return get(url, response);
+                }
+                return Result::failure(
+                    ErrorCode::InvalidConfiguration,
+                    "This HTTP client does not support GET with headers.");
+            }
```

> 用默认实现（非纯虚），所以测试里的 `FakeHttpClient` 不用改也能编译；只有需要带头的 GET 时才 override。

## 2. `include/KeygenSDK/WinHttpClient.h` + `src/WinHttpClient.cpp`

```cpp
// .h：声明带头的 get override
[[nodiscard]] Result get(
    std::string_view url,
    HttpResponse& response,
    const HttpHeaders& headers) const override;

// .cpp
Result WinHttpClient::get(
    std::string_view url,
    HttpResponse& response,
    const HttpHeaders& headers) const {
    return impl_->perform("GET", url, {}, false, headers, response);
}
```

## 3. `include/KeygenSDK/LocalLicenseState.h`

```diff
         std::string licenseExpiry;
+        std::vector<std::string> entitlements;
```

（并加 `#include <vector>`。）

## 4. `src/LocalLicenseSerialization.cpp`（schema v3 → v4）

```diff
-        constexpr int kVersion2 = 2;
-        constexpr int kCurrentVersion = 3;
+        constexpr int kVersion2 = 2;
+        constexpr int kVersion3 = 3;
+        constexpr int kCurrentVersion = 4;
```

serialize 的 license 对象加：

```diff
                         {"id", state.licenseId},
                         {"key", state.licenseKey},
-                        {"expiry", state.licenseExpiry}
+                        {"expiry", state.licenseExpiry},
+                        {"entitlements", state.entitlements}
```

deserialize：

- 版本校验加 `version != kVersion3`；
- `parsedState` 初始化加 `.entitlements = {}`；
- 读取：

```cpp
            if (license.contains("entitlements") &&
                license["entitlements"].is_array()) {
                for (const auto& item : license["entitlements"]) {
                    if (item.is_string()) {
                        parsedState.entitlements.push_back(item.get<std::string>());
                    }
                }
            }
```

## 5. `include/KeygenSDK/Client.h`

```diff
 #include <memory>
 #include <string>
+#include <vector>
 ...
             [[nodiscard]] std::string localLicensePath() const;
+
+            // Fetches the license's entitlements and persists them.
+            [[nodiscard]] Result refreshEntitlements();
+            [[nodiscard]] std::vector<std::string> entitlements() const;
+            [[nodiscard]] bool hasEntitlement(const std::string& code) const;
```

## 6. `src/Client.cpp`

- `Impl` 加成员 `std::vector<std::string> entitlements_;`（在 `licenseExpiry_` 之后）。
- 匿名命名空间加 `fetchEntitlements(...)`（GET `/licenses/{id}/entitlements`，带 `Authorization: License <key>`，
  解析 `data[].attributes.code`；4xx 当「无权益」返回成功，best-effort）。
- `makeLocalLicenseState` 加第 7 个参数 `const std::vector<std::string>& entitlements` 并写入状态。
- `loadLocalLicense`：`impl_->entitlements_ = state.entitlements;`
- `activate` / `renewMachineFile`：成功后 `(void)refreshEntitlements();`
- `importMachineFile` / `activate` / `renewMachineFile` 的 `makeLocalLicenseState` 调用补第 7 参 `impl_->entitlements_`。
- `deactivate`：`impl_->entitlements_.clear();`
- 新增三个公有方法：

```cpp
    Result Client::refreshEntitlements() { /* 校验状态 → fetchEntitlements → 更新 impl_->entitlements_ → 落盘 */ }
    std::vector<std::string> Client::entitlements() const { return impl_ ? impl_->entitlements_ : std::vector<std::string>{}; }
    bool Client::hasEntitlement(const std::string& code) const { /* 遍历匹配 */ }
```

## 7. C ABI

`include/KeygenSDK/keygensdk_c.h` 加：

```c
/* Writes the space-separated entitlement codes (UTF-8, NUL-terminated) into `out`.
 * Returns required bytes including NUL, or 0 when none / client NULL. */
KEYGENSDK_C_API size_t KeygenSDK_Client_GetEntitlements(
    KeygenSDK_Client* client, char* out, size_t size);

/* Returns 1 if the license has the given entitlement code, 0 otherwise. */
KEYGENSDK_C_API int KeygenSDK_Client_HasEntitlement(
    KeygenSDK_Client* client, const char* code);
```

`src/CApi.cpp` 加对应实现（`GetEntitlements` 用空格 join codes；`HasEntitlement` 调 `client.hasEntitlement`）。

---

## 8. 验证（真实服务器，当前 license 未绑权益 → 空）

`renewcheck`（activate → renew → verifyOffline → deactivate）全绿，且 `activate`/`renew` 内部已成功调用
`refreshEntitlements`（返回空权益，不报错）。`HasEntitlement("pro")` 当前返回 0（尚未在 Keygen 后台给 license 绑 `pro` 码）。

---

## 9. 兼容性

- 旧状态 v1/v2/v3 仍可读（entitlements 缺省为空）；下次 `activate/renew` 以 v4 重写。
- `refreshEntitlements` 是 **best-effort**：网络失败/4xx 时不阻塞主流程，权益按「无」（基础版）处理。
