# KeygenSDK：本地状态持久化 `licenseExpiry`（schema v2 → v3）

> 背景：`licenseExpiry`（许可证真实到期，来自 validate-key 的 `data.attributes.expiry`）此前只在内存里，
> 重启后 `loadLocalLicense()` 会把它清空，导致离线时客户端读不到「订阅到期时间」。
> 本改动把它写入本地 DPAPI 状态（schema v2 → v3），重启/离线也能读到。已验证（见第 4 节）。

---

## 1. `include/KeygenSDK/LocalLicenseState.h`

在 `machineFile` 之后加一个字段：

```cpp
    struct LocalLicenseState {
        std::string licenseId;
        std::string licenseKey;
        std::string machineId;
        std::string machineFingerprint;
        std::string machineFile;
        std::string licenseExpiry;   // ← 新增
        ...
```

---

## 2. `src/LocalLicenseSerialization.cpp`

### 2.1 版本号

```diff
         constexpr int kLegacyVersion = 1;
-        constexpr int kCurrentVersion = 2;
+        constexpr int kVersion2 = 2;
+        constexpr int kCurrentVersion = 3;
```

### 2.2 serialize：写入 expiry

```diff
                     "license",
                     {
                         {"id", state.licenseId},
-                        {"key", state.licenseKey}
+                        {"key", state.licenseKey},
+                        {"expiry", state.licenseExpiry}
                     }
                 },
```

### 2.3 deserialize：接受 1/2/3

```diff
             if (version != kLegacyVersion &&
-                version != kCurrentVersion) {
+                version != kVersion2 &&
+                version != kCurrentVersion) {
```

### 2.4 deserialize：读取 expiry + 机器文件条件放宽到 v2/v3

```diff
             LocalLicenseState parsedState{
                 .licenseId = license["id"].get<std::string>(),
                 .licenseKey = license["key"].get<std::string>(),
                 .machineId = machine["id"].get<std::string>(),
                 .machineFingerprint = machine["fingerprint"],
-                .machineFile = {}
+                .machineFile = {},
+                .licenseExpiry = {}
             };

-            if (version == kCurrentVersion) {
+            if (license.contains("expiry") &&
+                license["expiry"].is_string()) {
+
+                parsedState.licenseExpiry =
+                    license["expiry"].get<std::string>();
+            }
+
+            if (version == kVersion2 ||
+                version == kCurrentVersion) {
```

（后续机器文件缺失/为空的校验保持不变。）

---

## 3. `src/Client.cpp`

### 3.1 `makeLocalLicenseState` 加第 6 个参数

```diff
         LocalLicenseState makeLocalLicenseState(
             const std::string& licenseId,
             const std::string& licenseKey,
             const std::string& machineId,
             const std::string& machineFingerprint,
-            const std::string& machineFile) {
+            const std::string& machineFile,
+            const std::string& licenseExpiry) {

             return LocalLicenseState{
                 .licenseId = licenseId,
                 .licenseKey = licenseKey,
                 .machineId = machineId,
                 .machineFingerprint = machineFingerprint,
-                .machineFile = machineFile
+                .machineFile = machineFile,
+                .licenseExpiry = licenseExpiry
             };
         }
```

### 3.2 三个调用点补第 6 个参数

- `activate()`：末尾加 `validation.licenseExpiry`
- `renewMachineFile()`：末尾加 `impl_->licenseExpiry_`
- `importMachineFile()`：末尾加 `impl_->licenseExpiry_`

（后两处调用文本相同，都改成 6 参即可。）

### 3.3 `loadLocalLicense` 从状态恢复 expiry

```diff
         impl_->machineFileExpiry.clear();
-        impl_->licenseExpiry_.clear();
+        impl_->licenseExpiry_ = state.licenseExpiry;
         impl_->hasLocalLicense = true;
```

---

## 4. 验证结果（真实服务器）

`actcheck2`（激活 → 销毁 → 新建 client → `loadLocalLicense` → `verifyOffline`）：

```
[1] activate: ok  licenseId=5260220b-…  expiry=2026-12-30T05:30:39.174Z
[2] loadLocalLicense: ok  hasLocal=1
[3] verifyOffline: ok
    expiry(license)=2026-12-30T05:30:39.174Z      ← 重启后仍在（之前是空）
    machine_file_expiry=2027-01-03T05:30:29.270Z
[4] deactivate: ok
```

---

## 5. 兼容性说明

- **旧状态（v1/v2）仍可读**：deserialize 接受 1/2/3；v1/v2 没有 expiry，`licenseExpiry` 读成空串，
  下次 `activate/renew` 会以 v3 重写并带上 expiry。
- `machineFile` 的必填校验从「仅 v2」放宽到「v2 与 v3」；v1 仍不要求 file。
- `machineFileExpiry` 仍不持久化（它本就该由每次 `verifyOffline()` 现算）。
