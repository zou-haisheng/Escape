#include <cstdio>

#include "KeygenSDK/keygensdk_c.h"

int main() {
    KeygenSDK_UpdateConfig config = {};
    config.host = "https://license.staredium.online";
    config.account_id = "bb25cffe-d6c4-471d-95d3-75e6a6e536f2";
    config.product_id = "975505b6-80d3-460b-b2a7-a27f7f07f121";
    config.current_version = "1.0.0";
    config.channel = "stable";
    config.platform = "windows";
    config.arch = "x86";
    config.public_key = "dabdf1d46475a98116a9f715a79508f143a334912fb6f92f849bf00645e93ab9";
    config.timeout_seconds = 30;

    KeygenSDK_ErrorCode createErr = KEYGENSDK_ERROR_NONE;
    KeygenSDK_UpdateClient* client =
        KeygenSDK_UpdateClient_Create(&config, &createErr);
    if (!client) {
        std::printf("create failed: err=%d\n", (int)createErr);
        return 1;
    }

    KeygenSDK_ReleaseInfo info = {};
    KeygenSDK_Result result;
    KeygenSDK_UpdateClient_CheckForUpdate(client, &info, &result);

    std::printf("checkForUpdate: ok=%d err=%d msg=%s\n",
        result.ok, (int)result.error, result.message);
    if (result.ok) {
        std::printf("  version=%s\n  name=%s\n  filename=%s\n  filesize=%llu\n",
            info.version, info.name, info.artifact_filename,
            (unsigned long long)info.artifact_filesize);
    }

    KeygenSDK_UpdateClient_Destroy(client);
    return 0;
}
