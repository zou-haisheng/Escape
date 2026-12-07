#include <KeygenSDK/keygensdk_c.h>
#include <cstdio>
#include <cstring>

static int g_fail = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++g_fail; } else { std::printf("ok   %s\n", #cond); } } while (0)

int main() {
    KeygenSDK_ErrorCode err = KEYGENSDK_ERROR_NONE;

    // 1) NULL config -> NULL + INVALID_CONFIGURATION
    KeygenSDK_Client* c = KeygenSDK_Client_Create(nullptr, &err);
    CHECK(c == nullptr);
    CHECK(err == KEYGENSDK_ERROR_INVALID_CONFIGURATION);

    // 2) invalid UTF-8 path -> NULL + INVALID_CONFIGURATION
    KeygenSDK_Config cfg; std::memset(&cfg, 0, sizeof(cfg));
    cfg.host = "https://example.invalid";
    cfg.account_id = "test-account";
    cfg.local_license_path = "\xFF\xFF";
    err = KEYGENSDK_ERROR_NONE;
    c = KeygenSDK_Client_Create(&cfg, &err);
    CHECK(c == nullptr);
    CHECK(err == KEYGENSDK_ERROR_INVALID_CONFIGURATION);

    // 3) Chinese path (UTF-8 for "涓存椂鐩綍") -> Create OK
    KeygenSDK_Config cfg2; std::memset(&cfg2, 0, sizeof(cfg2));
    cfg2.host = "https://example.invalid";
    cfg2.account_id = "test-account";
    cfg2.timeout_seconds = 5;
    cfg2.local_license_path =
        "C:\\" "\xE4\xB8\xB4" "\xE6\x97\xB6" "\xE7\x9B\xAE" "\xE5\xBD\x95" "\\license.dat";
    c = KeygenSDK_Client_Create(&cfg2, &err);
    CHECK(c != nullptr);
    if (c) KeygenSDK_Client_Destroy(c);

    // 4) normal client (offline path only)
    KeygenSDK_Config cfg3; std::memset(&cfg3, 0, sizeof(cfg3));
    cfg3.host = "https://example.invalid";
    cfg3.account_id = "test-account";
    cfg3.timeout_seconds = 5;
    c = KeygenSDK_Client_Create(&cfg3, &err);
    CHECK(c != nullptr);

    // 5) machine fingerprint
    char fp[128]; fp[0] = 0;
    err = KeygenSDK_MachineFingerprint(fp, sizeof(fp));
    CHECK(err == KEYGENSDK_ERROR_NONE);
    CHECK(fp[0] != '\0');
    std::printf("fingerprint = %s\n", fp);

    // 6) no local license yet
    CHECK(KeygenSDK_Client_HasLocalLicense(c) == 0);

    // 7) loadLocalLicense -> no state (still none)
    KeygenSDK_Result r;
    KeygenSDK_Client_LoadLocalLicense(c, &r);
    std::printf("loadLocalLicense: ok=%d err=%d msg=%s\n", r.ok, (int)r.error, r.message);
    CHECK(KeygenSDK_Client_HasLocalLicense(c) == 0);

    // 8) verifyOffline -> OFFLINE_DATA_MISSING
    KeygenSDK_Client_VerifyOffline(c, &r);
    CHECK(!r.ok);
    CHECK(r.error == KEYGENSDK_ERROR_OFFLINE_DATA_MISSING);

    // 9) export machine file -> 0 (none checked out)
    CHECK(KeygenSDK_Client_ExportMachineFile(c, nullptr, 0) == 0);

    // 10) license info empty
    KeygenSDK_LicenseInfo info;
    KeygenSDK_Client_GetLicenseInfo(c, &info);
    CHECK(info.license_id[0] == '\0');
    CHECK(info.expiry[0] == '\0');

    // 11) validateOnline with empty key -> InvalidLicense (no network)
    KeygenSDK_Client_ValidateOnline(c, "", &r);
    CHECK(!r.ok);
    CHECK(r.error == KEYGENSDK_ERROR_INVALID_LICENSE);

    // 12) error-code mapping sample
    CHECK(std::strcmp(KeygenSDK_ErrorCode_ToString(KEYGENSDK_ERROR_LICENSE_EXPIRED), "license_expired") == 0);

    KeygenSDK_Client_Destroy(c);

    std::printf("\n%s (%d failures)\n", g_fail ? "SMOKE FAILED" : "SMOKE OK", g_fail);
    return g_fail ? 1 : 0;
}
