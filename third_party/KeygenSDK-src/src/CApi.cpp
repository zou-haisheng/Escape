#include "KeygenSDK/keygensdk_c.h"

#include "KeygenSDK/Client.h"
#include "KeygenSDK/Error.h"
#include "KeygenSDK/MachineIdentity.h"
#include "KeygenSDK/UpdateClient.h"

#include <cstring>
#include <exception>
#include <filesystem>
#include <string>
#include <utility>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* Keep the C error codes in sync with the C++ KeygenSDK::ErrorCode enum. */
static_assert(
    static_cast<int>(KEYGENSDK_ERROR_NONE) ==
        static_cast<int>(KeygenSDK::ErrorCode::None),
    "C error code NONE is out of sync with KeygenSDK::ErrorCode::None");
static_assert(
    static_cast<int>(KEYGENSDK_ERROR_OFFLINE_VERIFICATION_FAILED) ==
        static_cast<int>(KeygenSDK::ErrorCode::OfflineVerificationFailed),
    "C error codes are out of sync with KeygenSDK::ErrorCode");
static_assert(
    static_cast<int>(KEYGENSDK_ERROR_UNKNOWN) ==
        static_cast<int>(KeygenSDK::ErrorCode::Unknown),
    "C error code UNKNOWN is out of sync with KeygenSDK::ErrorCode::Unknown");

/* Opaque handle definition: wraps the C++ client. */
struct KeygenSDK_Client {
    KeygenSDK::Client client;

    explicit KeygenSDK_Client(KeygenSDK::Config config)
        : client(std::move(config)) {}
};

/* Opaque handle definition: wraps the C++ update client. */
struct KeygenSDK_UpdateClient {
    KeygenSDK::UpdateClient client;

    explicit KeygenSDK_UpdateClient(KeygenSDK::UpdateConfig config)
        : client(std::move(config)) {}
};

namespace {

    void clearResult(KeygenSDK_Result* out) {
        out->ok = 0;
        out->error = KEYGENSDK_ERROR_UNKNOWN;
        out->message[0] = '\0';
    }

    void copyString(char* dst, std::size_t dstSize, const char* src) {
        if (dstSize == 0) {
            return;
        }

        const std::size_t length = std::strlen(src);
        std::size_t count = length < dstSize - 1 ? length : dstSize - 1;

        /* Never cut a UTF-8 codepoint in half: back off continuation bytes. */
        while (count > 0 &&
               (static_cast<unsigned char>(src[count]) & 0xC0) == 0x80) {
            --count;
        }

        std::memcpy(dst, src, count);
        dst[count] = '\0';
    }

    void setError(
        KeygenSDK_Result* out,
        KeygenSDK_ErrorCode code,
        const char* message) {

        out->ok = 0;
        out->error = code;
        copyString(out->message, sizeof(out->message), message);
    }

    void fillResult(KeygenSDK_Result* out, const KeygenSDK::Result& result) {
        out->ok = result.ok ? 1 : 0;
        out->error = static_cast<KeygenSDK_ErrorCode>(result.error);
        copyString(out->message, sizeof(out->message), result.message.c_str());
    }

    bool utf8ToPath(const char* utf8, std::filesystem::path& out) {
        if (!utf8 || *utf8 == '\0') {
            out.clear();
            return true;
        }

        #ifdef _WIN32
            const int size = MultiByteToWideChar(
                CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, nullptr, 0);
            if (size <= 0) {
                return false;
            }

            std::wstring wide(static_cast<std::size_t>(size), L'\0');
            const int converted = MultiByteToWideChar(
                CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, wide.data(), size);
            if (converted != size) {
                return false;
            }

            wide.resize(static_cast<std::size_t>(size - 1));
            out = std::filesystem::path(std::move(wide));
        #else
            out = std::filesystem::path(utf8);
        #endif
            return true;
    }

    std::string acpToUtf8(const char* text) {
        if (!text || *text == '\0') {
            return {};
        }

#ifdef _WIN32
        const int wideLength = MultiByteToWideChar(CP_ACP, 0, text, -1, nullptr, 0);
        if (wideLength <= 0) {
            return text;
        }

        std::wstring wide(static_cast<std::size_t>(wideLength - 1), L'\0');
        MultiByteToWideChar(CP_ACP, 0, text, -1, wide.data(), wideLength);

        const int utf8Length = WideCharToMultiByte(
            CP_UTF8, 0, wide.data(), -1, nullptr, 0, nullptr, nullptr);
        if (utf8Length <= 0) {
            return text;
        }

        std::string utf8(static_cast<std::size_t>(utf8Length - 1), '\0');
        WideCharToMultiByte(
            CP_UTF8, 0, wide.data(), -1, utf8.data(), utf8Length, nullptr, nullptr);
        return utf8;
#else
        return text;
#endif
    }

    template <typename Fn>
    void callGuarded(KeygenSDK_Result* out, Fn&& fn) {
        try {
            fillResult(out, fn());
        } catch (const std::exception& exception) {
            const std::string message = acpToUtf8(exception.what());
            setError(
                out,
                KEYGENSDK_ERROR_UNKNOWN,
                message.empty() ? "internal error" : message.c_str());
        } catch (...) {
            setError(out, KEYGENSDK_ERROR_UNKNOWN, "unknown exception");
        }
    }

    bool buildConfig(const KeygenSDK_Config& config, KeygenSDK::Config& out) {
        out.host = config.host ? config.host : "";
        out.accountId = config.account_id ? config.account_id : "";
        out.accountPublicKey =
            config.account_public_key ? config.account_public_key : "";
        out.timeoutSeconds =
            config.timeout_seconds > 0 ? config.timeout_seconds : 15;

        if (config.local_license_path && *config.local_license_path != '\0') {
            std::filesystem::path path;
            if (!utf8ToPath(config.local_license_path, path)) {
                return false;
            }
            out.localLicensePath = std::move(path);
        }

        return true;
    }

    bool buildUpdateConfig(
        const KeygenSDK_UpdateConfig& config,
        KeygenSDK::UpdateConfig& out) {

        out.host = config.host ? config.host : "";
        out.accountId = config.account_id ? config.account_id : "";
        out.productId = config.product_id ? config.product_id : "";
        out.currentVersion =
            config.current_version ? config.current_version : "";
        out.channel =
            (config.channel && *config.channel) ? config.channel : "stable";
        out.platform =
            (config.platform && *config.platform) ? config.platform : "windows";
        out.arch = (config.arch && *config.arch) ? config.arch : "x64";
        out.package = config.package ? config.package : "";
        out.licenseKey = config.license_key ? config.license_key : "";
        out.publicKey = config.public_key ? config.public_key : "";
        out.timeoutSeconds =
            config.timeout_seconds > 0 ? config.timeout_seconds : 15;
        return true;
    }

    void copyReleaseInfo(
        const KeygenSDK::ReleaseInfo& src,
        KeygenSDK_ReleaseInfo& dst) {

        std::memset(&dst, 0, sizeof(dst));
        copyString(dst.id, sizeof(dst.id), src.id.c_str());
        copyString(dst.version, sizeof(dst.version), src.version.c_str());
        copyString(dst.name, sizeof(dst.name), src.name.c_str());
        copyString(
            dst.description, sizeof(dst.description),
            src.description.c_str());
        copyString(dst.channel, sizeof(dst.channel), src.channel.c_str());
        copyString(dst.tag, sizeof(dst.tag), src.tag.c_str());
        copyString(
            dst.artifact_id, sizeof(dst.artifact_id),
            src.artifact.id.c_str());
        copyString(
            dst.artifact_filename, sizeof(dst.artifact_filename),
            src.artifact.filename.c_str());
        copyString(
            dst.artifact_filetype, sizeof(dst.artifact_filetype),
            src.artifact.filetype.c_str());
        dst.artifact_filesize = src.artifact.filesize;
        copyString(
            dst.artifact_signature, sizeof(dst.artifact_signature),
            src.artifact.signature.c_str());
        copyString(
            dst.artifact_checksum, sizeof(dst.artifact_checksum),
            src.artifact.checksum.c_str());
    }

    KeygenSDK::ReleaseInfo toCppRelease(
        const KeygenSDK_ReleaseInfo& c) {

        KeygenSDK::ReleaseInfo out;
        out.id = c.id;
        out.version = c.version;
        out.name = c.name;
        out.description = c.description;
        out.channel = c.channel;
        out.tag = c.tag;
        out.artifact.id = c.artifact_id;
        out.artifact.filename = c.artifact_filename;
        out.artifact.filetype = c.artifact_filetype;
        out.artifact.filesize = c.artifact_filesize;
        out.artifact.signature = c.artifact_signature;
        out.artifact.checksum = c.artifact_checksum;
        return out;
    }

} // namespace

extern "C" {

KeygenSDK_Client* KeygenSDK_Client_Create(
    const KeygenSDK_Config* config,
    KeygenSDK_ErrorCode* out_error) {

    if (!config) {
        if (out_error) {
            *out_error = KEYGENSDK_ERROR_INVALID_CONFIGURATION;
        }
        return nullptr;
    }

    try {
        KeygenSDK::Config built;
        if (!buildConfig(*config, built)) {
            if (out_error) {
                *out_error = KEYGENSDK_ERROR_INVALID_CONFIGURATION;
            }
            return nullptr;
        }
        if (out_error) {
            *out_error = KEYGENSDK_ERROR_NONE;
        }
        return new KeygenSDK_Client(std::move(built));
    } catch (...) {
        if (out_error) {
            *out_error = KEYGENSDK_ERROR_UNKNOWN;
        }
        return nullptr;
    }
}

void KeygenSDK_Client_Destroy(KeygenSDK_Client* client) {
    delete client;
}

void KeygenSDK_Client_ValidateOnline(
    KeygenSDK_Client* client,
    const char* license_key,
    KeygenSDK_Result* out) {

    if (!out) {
        return;
    }
    clearResult(out);

    if (!client) {
        setError(out, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }

    callGuarded(out, [&] {
        return client->client.validateOnline(license_key ? license_key : "");
    });
}

void KeygenSDK_Client_Activate(
    KeygenSDK_Client* client,
    const char* license_key,
    KeygenSDK_Result* out) {

    if (!out) {
        return;
    }
    clearResult(out);

    if (!client) {
        setError(out, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }

    callGuarded(out, [&] {
        return client->client.activate(license_key ? license_key : "");
    });
}

void KeygenSDK_Client_VerifyOffline(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out) {

    if (!out) {
        return;
    }
    clearResult(out);

    if (!client) {
        setError(out, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }

    callGuarded(out, [&] { return client->client.verifyOffline(); });
}

void KeygenSDK_Client_Deactivate(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out) {

    if (!out) {
        return;
    }
    clearResult(out);

    if (!client) {
        setError(out, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }

    callGuarded(out, [&] { return client->client.deactivate(); });
}

void KeygenSDK_Client_Renew(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out) {

    if (!out) {
        return;
    }
    clearResult(out);

    if (!client) {
        setError(out, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }

    callGuarded(out, [&] { return client->client.renewMachineFile(); });
}

void KeygenSDK_Client_LoadLocalLicense(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out) {

    if (!out) {
        return;
    }
    clearResult(out);

    if (!client) {
        setError(out, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }

    callGuarded(out, [&] { return client->client.loadLocalLicense(); });
}

int KeygenSDK_Client_HasLocalLicense(const KeygenSDK_Client* client) {
    if (!client) {
        return 0;
    }

    try {
        return client->client.hasLocalLicense() ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

const char* KeygenSDK_ErrorCode_ToString(KeygenSDK_ErrorCode code) {
    return KeygenSDK::toString(static_cast<KeygenSDK::ErrorCode>(code)).data();
}

KeygenSDK_ErrorCode KeygenSDK_MachineFingerprint(char* out, size_t size) {
    if (!out || size == 0) {
        return KEYGENSDK_ERROR_INVALID_CONFIGURATION;
    }

    try {
        std::string fingerprint;
        const KeygenSDK::Result result =
            KeygenSDK::MachineIdentity::fingerprint(fingerprint);

        if (!result.ok) {
            return static_cast<KeygenSDK_ErrorCode>(result.error);
        }

        copyString(out, size, fingerprint.c_str());
        return KEYGENSDK_ERROR_NONE;
    } catch (...) {
        return KEYGENSDK_ERROR_UNKNOWN;
    }
}

size_t KeygenSDK_Client_ExportMachineFile(
    KeygenSDK_Client* client,
    char* out,
    size_t size,
    KeygenSDK_Result* result) {

    if (result) {
        result->ok = 0;
        result->error = KEYGENSDK_ERROR_UNKNOWN;
        result->message[0] = '\0';
    }

    if (!client) {
        if (result) {
            setError(result, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        }
        return 0;
    }

    try {
        const std::string machineFile =
            client->client.exportMachineFile();

        if (machineFile.empty()) {
            if (result) {
                setError(
                    result,
                    KEYGENSDK_ERROR_LOCAL_STATE_NOT_FOUND,
                    "No machine file is available.");
            }
            return 0;
        }

        const std::size_t required = machineFile.size() + 1;

        if (out != nullptr && size >= required) {
            std::memcpy(out, machineFile.c_str(), required);
        }

        if (result) {
            result->ok = 1;
            result->error = KEYGENSDK_ERROR_NONE;
            result->message[0] = '\0';
        }

        return required;
    } catch (...) {
        if (result) {
            setError(result, KEYGENSDK_ERROR_UNKNOWN, "internal error");
        }
        return 0;
    }
}

void KeygenSDK_Client_ImportMachineFile(
    KeygenSDK_Client* client,
    const char* machine_file,
    KeygenSDK_Result* out) {

    if (!out) {
        return;
    }
    clearResult(out);

    if (!client) {
        setError(out, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }

    callGuarded(out, [&] {
        return client->client.importMachineFile(
            machine_file ? machine_file : "");
    });
}

void KeygenSDK_Client_GetLicenseInfo(
    KeygenSDK_Client* client,
    KeygenSDK_LicenseInfo* out) {

    if (!out) {
        return;
    }

    out->license_id[0] = '\0';
    out->expiry[0] = '\0';
    out->machine_file_expiry[0] = '\0';

    if (!client) {
        return;
    }

    try {
        copyString(
            out->license_id,
            sizeof(out->license_id),
            client->client.licenseId().c_str());
        copyString(
            out->expiry,
            sizeof(out->expiry),
            client->client.licenseExpiry().c_str());
        copyString(
            out->machine_file_expiry,
            sizeof(out->machine_file_expiry),
            client->client.machineFileExpiry().c_str());
    } catch (...) {
        // Leave fields empty on unexpected failure.
    }
}

void KeygenSDK_Client_GetLocalLicensePath(
    KeygenSDK_Client* client,
    char* out,
    size_t size) {

    if (!out || size == 0) {
        return;
    }
    out[0] = '\0';

    if (!client) {
        return;
    }

    try {
        copyString(
            out,
            size,
            client->client.localLicensePath().c_str());
    } catch (...) {
        out[0] = '\0';
    }
}

size_t KeygenSDK_Client_GetEntitlements(
    KeygenSDK_Client* client,
    char* out,
    size_t size) {

    if (!client) {
        return 0;
    }

    std::string joined;

    try {
        const auto codes = client->client.entitlements();
        for (std::size_t i = 0; i < codes.size(); ++i) {
            if (i != 0) {
                joined += ' ';
            }
            joined += codes[i];
        }
    } catch (...) {
        return 0;
    }

    if (joined.empty()) {
        return 0;
    }

    const std::size_t required = joined.size() + 1;

    if (!out || size == 0) {
        return required;
    }

    copyString(out, size, joined.c_str());
    return required;
}

int KeygenSDK_Client_HasEntitlement(
    KeygenSDK_Client* client,
    const char* code) {

    if (!client || !code) {
        return 0;
    }

    try {
        return client->client.hasEntitlement(code) ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

KeygenSDK_UpdateClient* KeygenSDK_UpdateClient_Create(
    const KeygenSDK_UpdateConfig* config,
    KeygenSDK_ErrorCode* out_error) {

    if (out_error) {
        *out_error = KEYGENSDK_ERROR_NONE;
    }

    if (!config) {
        if (out_error) {
            *out_error = KEYGENSDK_ERROR_INVALID_CONFIGURATION;
        }
        return nullptr;
    }

    try {
        KeygenSDK::UpdateConfig built;
        if (!buildUpdateConfig(*config, built)) {
            if (out_error) {
                *out_error = KEYGENSDK_ERROR_INVALID_CONFIGURATION;
            }
            return nullptr;
        }
        return new KeygenSDK_UpdateClient(std::move(built));
    } catch (const std::exception&) {
        if (out_error) {
            *out_error = KEYGENSDK_ERROR_UNKNOWN;
        }
        return nullptr;
    } catch (...) {
        if (out_error) {
            *out_error = KEYGENSDK_ERROR_UNKNOWN;
        }
        return nullptr;
    }
}

void KeygenSDK_UpdateClient_Destroy(KeygenSDK_UpdateClient* client) {
    delete client;
}

void KeygenSDK_UpdateClient_CheckForUpdate(
    KeygenSDK_UpdateClient* client,
    KeygenSDK_ReleaseInfo* out,
    KeygenSDK_Result* result) {

    if (!result) {
        return;
    }
    clearResult(result);

    if (!client) {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }
    if (!out) {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "out is null");
        return;
    }

    callGuarded(result, [&] {
        KeygenSDK::ReleaseInfo release;
        const KeygenSDK::Result r =
            client->client.checkForUpdate(release);
        if (r.ok) {
            copyReleaseInfo(release, *out);
        }
        return r;
    });
}

void KeygenSDK_UpdateClient_DownloadUpdate(
    KeygenSDK_UpdateClient* client,
    const KeygenSDK_ReleaseInfo* release,
    const char* destination,
    KeygenSDK_DownloadProgressCallback on_progress,
    void* user_data,
    const int* cancel,
    KeygenSDK_Result* result) {

    if (!result) {
        return;
    }
    clearResult(result);

    if (!client) {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }
    if (!release) {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "release is null");
        return;
    }
    if (!destination || *destination == '\0') {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION,
            "destination is empty");
        return;
    }

    std::filesystem::path path;
    if (!utf8ToPath(destination, path)) {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION,
            "destination is not valid UTF-8");
        return;
    }

    const KeygenSDK::ReleaseInfo cppRelease = toCppRelease(*release);

    KeygenSDK::DownloadProgressCallback progress;
    if (on_progress) {
        progress = [on_progress, user_data](
                       const KeygenSDK::DownloadProgress& p) {
            KeygenSDK_DownloadProgress cp;
            cp.downloaded_bytes = p.downloadedBytes;
            cp.total_bytes = p.totalBytes;
            on_progress(&cp, user_data);
        };
    }

    const std::function<bool()> shouldCancel =
        [cancel] { return cancel != nullptr && *cancel != 0; };

    callGuarded(result, [&] {
        return client->client.downloadUpdate(
            cppRelease, path, progress, shouldCancel);
    });
}

void KeygenSDK_UpdateClient_VerifyArtifact(
    KeygenSDK_UpdateClient* client,
    const char* file,
    const KeygenSDK_ReleaseInfo* release,
    KeygenSDK_Result* result) {

    if (!result) {
        return;
    }
    clearResult(result);

    if (!client) {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }
    if (!file || *file == '\0') {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "file is empty");
        return;
    }
    if (!release) {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "release is null");
        return;
    }

    std::filesystem::path path;
    if (!utf8ToPath(file, path)) {
        setError(
            result, KEYGENSDK_ERROR_INVALID_CONFIGURATION,
            "file is not valid UTF-8");
        return;
    }

    const KeygenSDK::ReleaseInfo cppRelease = toCppRelease(*release);

    callGuarded(result, [&] {
        return client->client.verifyArtifact(path, cppRelease);
    });
}

} // extern "C"
