#ifndef KEYGENSDK_C_API_H
#define KEYGENSDK_C_API_H

#include <stddef.h>
#include <stdint.h>

/*
 * KeygenSDK C ABI bridge.
 *
 * This header is available when the SDK is built with
 * -DKEYGENSDK_BUILD_C_API=ON. It exposes an opaque client handle plus
 * C-friendly config/result structs, and can be included from both C and C++.
 *
 * Typical usage:
 *
 *     KeygenSDK_Config config = {0};
 *     config.host = "https://example.com";
 *     config.account_id = "your-account-id";
 *     config.timeout_seconds = 15;
 *
 *     KeygenSDK_Client* client = KeygenSDK_Client_Create(&config);
 *     if (!client) { ... }
 *
 *     KeygenSDK_Result result;
 *     KeygenSDK_Client_ValidateOnline(client, "YOUR_LICENSE_KEY", &result);
 *     if (!result.ok) {
 *         printf("error %d: %s\n", (int)result.error, result.message);
 *     }
 *
 *     KeygenSDK_Client_Destroy(client);
 */

#ifdef _WIN32
#  if defined(KEYGENSDK_C_API_SHARED)
#    if defined(KEYGENSDK_C_API_EXPORTS)
#      define KEYGENSDK_C_API __declspec(dllexport)
#    else
#      define KEYGENSDK_C_API __declspec(dllimport)
#    endif
#  else
#    define KEYGENSDK_C_API
#  endif
#else
#  define KEYGENSDK_C_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Error codes. The explicit values mirror KeygenSDK::ErrorCode so that the
 * two enums can be mapped with a plain cast.
 */
typedef enum KeygenSDK_ErrorCode {
    KEYGENSDK_ERROR_NONE = 0,
    KEYGENSDK_ERROR_INVALID_CONFIGURATION = 1,
    KEYGENSDK_ERROR_NETWORK = 2,
    KEYGENSDK_ERROR_INVALID_LICENSE = 3,
    KEYGENSDK_ERROR_LOCAL_STATE_NOT_FOUND = 4,
    KEYGENSDK_ERROR_LOCAL_STORAGE = 5,
    KEYGENSDK_ERROR_LICENSE_EXPIRED = 6,
    KEYGENSDK_ERROR_LICENSE_SUSPENDED = 7,
    KEYGENSDK_ERROR_LICENSE_REVOKED = 8,
    KEYGENSDK_ERROR_LICENSE_OVERDUE = 9,
    KEYGENSDK_ERROR_MACHINE_LIMIT_REACHED = 10,
    KEYGENSDK_ERROR_ACTIVATION_FAILED = 11,
    KEYGENSDK_ERROR_OFFLINE_DATA_MISSING = 12,
    KEYGENSDK_ERROR_OFFLINE_VERIFICATION_FAILED = 13,
    KEYGENSDK_ERROR_INVALID_RESPONSE = 14,
    KEYGENSDK_ERROR_SERVER = 15,
    KEYGENSDK_ERROR_UNKNOWN = 16,
    KEYGENSDK_ERROR_NO_UPDATE_AVAILABLE = 17,
    KEYGENSDK_ERROR_UPDATE_CANCELLED = 18,
    KEYGENSDK_ERROR_UPDATE_WRITE_FAILED = 19,
    KEYGENSDK_ERROR_UPDATE_INTEGRITY_MISMATCH = 20,
    KEYGENSDK_ERROR_UPDATE_SIGNATURE_INVALID = 21,
    KEYGENSDK_ERROR_UPDATE_VERIFICATION_CONFIG = 22
} KeygenSDK_ErrorCode;

/* Result of an SDK operation. `message` is always NUL-terminated. */
typedef struct KeygenSDK_Result {
    int ok;
    KeygenSDK_ErrorCode error;
    char message[256];
} KeygenSDK_Result;

/* Configuration passed to KeygenSDK_Client_Create(). All string fields are UTF-8. */
typedef struct KeygenSDK_Config {
    const char* host;                /* required, https:// URL */
    const char* account_id;          /* required */
    const char* account_public_key;  /* hex Ed25519 public key, needed for verifyOffline */
    long timeout_seconds;            /* <= 0 means the default (15) */
    const char* local_license_path;  /* optional, UTF-8; NULL means the default path */
} KeygenSDK_Config;

/* Opaque client handle. */
typedef struct KeygenSDK_Client KeygenSDK_Client;

/* License metadata available after activation or offline verification. */
typedef struct KeygenSDK_LicenseInfo {
    char license_id[128];      /* license UUID; empty when unknown */
    char expiry[64];           /* license expiry (ISO 8601); empty when unknown */
    char machine_file_expiry[64]; /* machine-file TTL expiry; empty when unknown */
} KeygenSDK_LicenseInfo;

/*
 * Creates a client. On failure returns NULL and, when `out_error` is non-NULL, stores
 * the reason there: KEYGENSDK_ERROR_INVALID_CONFIGURATION for a NULL `config` or an
 * invalid UTF-8 `local_license_path`, otherwise KEYGENSDK_ERROR_UNKNOWN (for example,
 * allocation failure). `out_error` may be NULL.
 */
KEYGENSDK_C_API KeygenSDK_Client* KeygenSDK_Client_Create(
    const KeygenSDK_Config* config,
    KeygenSDK_ErrorCode* out_error);

/*
 * Backward-compatible wrapper for the original single-argument
 * `KeygenSDK_Client_Create(config)` signature.
 */
#define KeygenSDK_Client_Create_Compat(config) \
    KeygenSDK_Client_Create((config), NULL)

/* Destroys a client created by KeygenSDK_Client_Create(). NULL is a no-op. */
KEYGENSDK_C_API void KeygenSDK_Client_Destroy(KeygenSDK_Client* client);

/* Fills `out` with the result. `out` must not be NULL. */
KEYGENSDK_C_API void KeygenSDK_Client_ValidateOnline(
    KeygenSDK_Client* client,
    const char* license_key,
    KeygenSDK_Result* out);

KEYGENSDK_C_API void KeygenSDK_Client_Activate(
    KeygenSDK_Client* client,
    const char* license_key,
    KeygenSDK_Result* out);

KEYGENSDK_C_API void KeygenSDK_Client_VerifyOffline(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out);

KEYGENSDK_C_API void KeygenSDK_Client_Deactivate(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out);

/* Re-validates the stored license and checks out a fresh machine file for the existing
 * machine (renews the machine-file TTL). Requires an existing local license. */
KEYGENSDK_C_API void KeygenSDK_Client_Renew(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out);

KEYGENSDK_C_API void KeygenSDK_Client_LoadLocalLicense(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out);

/* Returns 1 if a local license is currently loaded, 0 otherwise. */
KEYGENSDK_C_API int KeygenSDK_Client_HasLocalLicense(const KeygenSDK_Client* client);

/* Returns a stable, NUL-terminated, human-readable error name. */
KEYGENSDK_C_API const char* KeygenSDK_ErrorCode_ToString(KeygenSDK_ErrorCode code);

/* Computes the machine fingerprint (hex SHA-256 of the Windows MachineGuid) and writes
 * it to `out` (up to `size` bytes, NUL-terminated). Returns KEYGENSDK_ERROR_NONE on
 * success. */
KEYGENSDK_C_API KeygenSDK_ErrorCode KeygenSDK_MachineFingerprint(
    char* out,
    size_t size);

/* Writes the checked-out machine file to `out` (up to `size` bytes). Returns the number
 * of bytes required including the NUL terminator, or 0 on error. Pass `out == NULL` to
 * query the required size first. When `result` is non-NULL, it reports success/failure:
 * KEYGENSDK_ERROR_LOCAL_STATE_NOT_FOUND means no machine file has been checked out yet. */
KEYGENSDK_C_API size_t KeygenSDK_Client_ExportMachineFile(
    KeygenSDK_Client* client,
    char* out,
    size_t size,
    KeygenSDK_Result* result);

/* Imports a checked-out machine file and persists it. Requires an already loaded or
 * activated local license state. */
KEYGENSDK_C_API void KeygenSDK_Client_ImportMachineFile(
    KeygenSDK_Client* client,
    const char* machine_file,
    KeygenSDK_Result* out);

/* Fills `out` with the loaded license metadata. Fields are NUL-terminated and empty when
 * unknown (`expiry` is only known after a successful offline verification). */
KEYGENSDK_C_API void KeygenSDK_Client_GetLicenseInfo(
    KeygenSDK_Client* client,
    KeygenSDK_LicenseInfo* out);

/* Writes the resolved local license file path (UTF-8) to `out` (up to `size` bytes,
 * NUL-terminated). Useful for verifying UTF-8 path handling. */
KEYGENSDK_C_API void KeygenSDK_Client_GetLocalLicensePath(
    KeygenSDK_Client* client,
    char* out,
    size_t size);

/* Writes the space-separated entitlement codes (UTF-8, NUL-terminated) into `out`.
 * Returns required bytes including NUL, or 0 when none / client NULL. */
KEYGENSDK_C_API size_t KeygenSDK_Client_GetEntitlements(
    KeygenSDK_Client* client, char* out, size_t size);

/* Returns 1 if the license has the given entitlement code, 0 otherwise. */
KEYGENSDK_C_API int KeygenSDK_Client_HasEntitlement(
    KeygenSDK_Client* client, const char* code);

/* === Keygen Distribute update module (v1.1.0) === */

typedef struct KeygenSDK_UpdateClient KeygenSDK_UpdateClient;

/* Update-client configuration. String fields are UTF-8 `const char*` and may be NULL.
 * `channel`/`platform`/`arch` fall back to "stable"/"windows"/"x64" when NULL/empty. */
typedef struct {
    const char* host;
    const char* account_id;
    const char* product_id;
    const char* current_version;
    const char* channel;
    const char* platform;
    const char* arch;
    const char* package;
    const char* license_key;
    const char* public_key;
    long timeout_seconds;
} KeygenSDK_UpdateConfig;

typedef struct {
    uint64_t downloaded_bytes;
    uint64_t total_bytes;
} KeygenSDK_DownloadProgress;

typedef void (*KeygenSDK_DownloadProgressCallback)(
    const KeygenSDK_DownloadProgress* progress,
    void* user_data);

/* Zero-initialize before first use; CheckForUpdate fills it. */
typedef struct {
    char id[128];
    char version[64];
    char name[256];
    char description[4096];
    char channel[32];
    char tag[128];
    char artifact_id[128];
    char artifact_filename[256];
    char artifact_filetype[32];
    uint64_t artifact_filesize;
    char artifact_signature[256];
    char artifact_checksum[256];
} KeygenSDK_ReleaseInfo;

/* Creates an update client. `config` must not be NULL. Returns NULL on failure and
 * sets `out_error` (optional) to the reason. */
KEYGENSDK_C_API KeygenSDK_UpdateClient* KeygenSDK_UpdateClient_Create(
    const KeygenSDK_UpdateConfig* config,
    KeygenSDK_ErrorCode* out_error);

KEYGENSDK_C_API void KeygenSDK_UpdateClient_Destroy(
    KeygenSDK_UpdateClient* client);

/* Checks for the latest upgrade. On success result.ok is 1 and `out` is filled;
 * result.error is KEYGENSDK_ERROR_NO_UPDATE_AVAILABLE when already up to date. */
KEYGENSDK_C_API void KeygenSDK_UpdateClient_CheckForUpdate(
    KeygenSDK_UpdateClient* client,
    KeygenSDK_ReleaseInfo* out,
    KeygenSDK_Result* result);

/* Downloads the release artifact to `destination` (UTF-8 path). `on_progress` and
 * `cancel` are optional; `cancel` points to an int (0 = continue, non-zero = cancel). */
KEYGENSDK_C_API void KeygenSDK_UpdateClient_DownloadUpdate(
    KeygenSDK_UpdateClient* client,
    const KeygenSDK_ReleaseInfo* release,
    const char* destination,
    KeygenSDK_DownloadProgressCallback on_progress,
    void* user_data,
    const int* cancel,
    KeygenSDK_Result* result);

/* Verifies the downloaded file's Ed25519ph signature and SHA-512 checksum. */
KEYGENSDK_C_API void KeygenSDK_UpdateClient_VerifyArtifact(
    KeygenSDK_UpdateClient* client,
    const char* file,
    const KeygenSDK_ReleaseInfo* release,
    KeygenSDK_Result* result);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* KEYGENSDK_C_API_H */
