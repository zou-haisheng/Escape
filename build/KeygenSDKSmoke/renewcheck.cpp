#include <KeygenSDK/keygensdk_c.h>
#include <cstdio>
#include <cstring>

static const char* kHost = "https://license.staredium.online";
static const char* kAccountId = "bb25cffe-d6c4-471d-95d3-75e6a6e536f2";
static const char* kPublicKey = "6fd9350f5572d57d60c1ae0030cfc8bf1106b79352d847d85a45cc6bfcfc3804";
static const char* kStatePath = "D:\\Project\\Escape\\build\\keygensdk-m1\\renewcheck-license.dat";
static const char* kKey =
    "key/eyJhY2NvdW50Ijp7ImlkIjoiYmIyNWNmZmUtZDZjNC00NzFkLTk1ZDMtNzVlNmE2ZTUzNmYyIn0sInByb2R1Y3QiOnsiaWQiOiI5NzU1MDViNi04MGQzLTQ2MGItYjJhNy1hMjdmN2YwN2YxMjEifSwicG9saWN5Ijp7ImlkIjoiNjhiMmJiN2MtMjJlYy00ZWUzLWI1NjctYjM2YzkwZTVkNGYzIiwiZHVyYXRpb24iOjI2Mjk3NDZ9LCJ1c2VyIjpudWxsLCJsaWNlbnNlIjp7ImlkIjoiNTI2MDIyMGItMzdkYi00ODU0LWI1NDYtN2ZjZTI4Y2UwZjQzIiwiY3JlYXRlZCI6IjIwMjYtMDgtMjVUMTc6MTI6NTcuMjg0WiIsImV4cGlyeSI6IjIwMjYtMDktMjVUMTc6MTI6NTcuMjk2WiJ9fQ==.qV_X6B2DCr5aM7DusjpTc8CeHydvsq7cGqlgepO0jmuvvOO0kIxCE9N0jn4SkXP5bdOrQrDLR9EGFkh9Eo-HAA==";

static void show(const char* tag, const KeygenSDK_Result& r) {
    std::printf("%s: ok=%d err=%d(%s) msg=%s\n",
        tag, r.ok, (int)r.error, KeygenSDK_ErrorCode_ToString(r.error), r.message);
}

int main() {
    KeygenSDK_Config cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.host = kHost;
    cfg.account_id = kAccountId;
    cfg.account_public_key = kPublicKey;
    cfg.timeout_seconds = 30;
    cfg.local_license_path = kStatePath;

    KeygenSDK_ErrorCode err = KEYGENSDK_ERROR_NONE;
    KeygenSDK_Client* c = KeygenSDK_Client_Create(&cfg, &err);
    if (!c) { std::printf("Create failed: %d\n", (int)err); return 1; }

    KeygenSDK_Result r;

    show("[1] activate", ([&]{ KeygenSDK_Client_Activate(c, kKey, &r); return r; })());

    show("[2] renew", ([&]{ KeygenSDK_Client_Renew(c, &r); return r; })());

    show("[3] verifyOffline", ([&]{ KeygenSDK_Client_VerifyOffline(c, &r); return r; })());

    KeygenSDK_LicenseInfo info;
    KeygenSDK_Client_GetLicenseInfo(c, &info);
    std::printf("    licenseId=%s expiry=%s machine_file_expiry=%s\n",
        info.license_id, info.expiry, info.machine_file_expiry);

    show("[4] deactivate", ([&]{ KeygenSDK_Client_Deactivate(c, &r); return r; })());

    KeygenSDK_Client_Destroy(c);
    return 0;
}
