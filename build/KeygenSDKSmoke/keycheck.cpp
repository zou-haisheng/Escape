#include <KeygenSDK/keygensdk_c.h>
#include <cstdio>
#include <cstring>

int main() {
    KeygenSDK_Config cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.host = "https://license.staredium.online";
    cfg.account_id = "bb25cffe-d6c4-471d-95d3-75e6a6e536f2";
    cfg.timeout_seconds = 30;

    KeygenSDK_ErrorCode err = KEYGENSDK_ERROR_NONE;
    KeygenSDK_Client* c = KeygenSDK_Client_Create(&cfg, &err);
    if (!c) { std::printf("Create failed: %d (%s)\n", (int)err, KeygenSDK_ErrorCode_ToString(err)); return 1; }

    const char* key =
        "key/eyJhY2NvdW50Ijp7ImlkIjoiYmIyNWNmZmUtZDZjNC00NzFkLTk1ZDMtNzVlNmE2ZTUzNmYyIn0sInByb2R1Y3QiOnsiaWQiOiI5NzU1MDViNi04MGQzLTQ2MGItYjJhNy1hMjdmN2YwN2YxMjEifSwicG9saWN5Ijp7ImlkIjoiNjhiMmJiN2MtMjJlYy00ZWUzLWI1NjctYjM2YzkwZTVkNGYzIiwiZHVyYXRpb24iOjI2Mjk3NDZ9LCJ1c2VyIjpudWxsLCJsaWNlbnNlIjp7ImlkIjoiNTI2MDIyMGItMzdkYi00ODU0LWI1NDYtN2ZjZTI4Y2UwZjQzIiwiY3JlYXRlZCI6IjIwMjYtMDgtMjVUMTc6MTI6NTcuMjg0WiIsImV4cGlyeSI6IjIwMjYtMDktMjVUMTc6MTI6NTcuMjk2WiJ9fQ==.qV_X6B2DCr5aM7DusjpTc8CeHydvsq7cGqlgepO0jmuvvOO0kIxCE9N0jn4SkXP5bdOrQrDLR9EGFkh9Eo-HAA==";

    KeygenSDK_Result r;
    KeygenSDK_Client_ValidateOnline(c, key, &r);
    std::printf("validateOnline: ok=%d err=%d(%s) msg=%s\n",
        r.ok, (int)r.error, KeygenSDK_ErrorCode_ToString(r.error), r.message);

    KeygenSDK_Client_Destroy(c);
    return 0;
}
