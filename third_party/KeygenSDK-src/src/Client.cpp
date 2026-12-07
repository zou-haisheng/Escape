#include "KeygenSDK/Client.h"
#include "KeygenSDK/WinHttpClient.h"
#include "KeygenSDK/MachineIdentity.h"
#include "KeygenSDK/FileLocalLicenseStore.h"
#include "KeygenSDK/LocalLicenseStore.h"
#include "KeygenSDK/LocalLicenseState.h"
#include "KeygenSDK/MachineFileVerifier.h"

#include <nlohmann/json.hpp>

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <stdexcept>

namespace KeygenSDK {

    namespace {

        std::filesystem::path defaultLocalLicensePath() {

            wchar_t buffer[32768]{};

            const DWORD length =
                GetEnvironmentVariableW(
                    L"LOCALAPPDATA",
                    buffer,
                    static_cast<DWORD>(std::size(buffer)));

            if (length == 0 ||
                length >= std::size(buffer)) {

                return {};
            }

            return std::filesystem::path(buffer) /
                L"KeygenSDK" /
                L"license.dat";
        }

        std::string pathToUtf8(const std::filesystem::path& path) {
            const std::wstring wide = path.wstring();
            if (wide.empty()) {
                return {};
            }

            const int length = WideCharToMultiByte(
                CP_UTF8, 0, wide.data(), -1, nullptr, 0, nullptr, nullptr);
            if (length <= 0) {
                return {};
            }

            std::string utf8(static_cast<std::size_t>(length - 1), '\0');
            WideCharToMultiByte(
                CP_UTF8, 0, wide.data(), -1, utf8.data(), length, nullptr, nullptr);
            return utf8;
        }

        std::string normalizeHost(std::string host) {
            while (!host.empty() && std::isspace(static_cast<unsigned char>(host.back()))) {
                host.pop_back();
            }
            while (!host.empty() && std::isspace(static_cast<unsigned char>(host.front()))) {
                host.erase(host.begin());
            }
            while (!host.empty() && host.back() == '/') {
                host.pop_back();
            }
            return host;
        }

        bool validConfig(const Config& config) {
            const auto host = normalizeHost(config.host);

            if (host.empty() ||
                host.rfind("https://", 0) != 0) {
                return false;
            }

            const auto authority = host.substr(8);

            return !authority.empty() &&
                authority.find('/') == std::string::npos &&
                !config.accountId.empty() &&
                config.timeoutSeconds > 0;
        }

        std::string buildValidationUrl(const Config& config) {
            const auto host = normalizeHost(config.host);

            return host +
                "/v1/accounts/" +
                config.accountId +
                "/licenses/actions/validate-key";
        }

        std::string extractLicenseExpiry(const nlohmann::json& json) {
            if (json.contains("data") &&
                json["data"].is_object() &&
                json["data"].contains("attributes") &&
                json["data"]["attributes"].is_object() &&
                json["data"]["attributes"].contains("expiry") &&
                json["data"]["attributes"]["expiry"].is_string()) {

                return json["data"]["attributes"]["expiry"].get<std::string>();
            }
            return {};
        }

        std::vector<std::string> parseEntitlements(const nlohmann::json& json) {
            std::vector<std::string> codes;

            if (json.contains("data") && json["data"].is_array()) {
                for (const auto& item : json["data"]) {
                    if (item.is_object() &&
                        item.contains("attributes") &&
                        item["attributes"].is_object() &&
                        item["attributes"].contains("code") &&
                        item["attributes"]["code"].is_string()) {

                        codes.push_back(
                            item["attributes"]["code"].get<std::string>());
                    }
                }
            }

            return codes;
        }

        Result fetchEntitlements(
            IHttpClient& httpClient,
            const Config& config,
            const std::string& licenseId,
            const std::string& licenseKey,
            std::vector<std::string>& out) {

            const std::string url =
                normalizeHost(config.host) +
                "/v1/accounts/" +
                config.accountId +
                "/licenses/" +
                licenseId +
                "/entitlements";

            const HttpHeaders headers = {
                "Authorization: License " + licenseKey
            };

            HttpResponse response;

            const Result httpResult =
                httpClient.get(url, response, headers);

            if (!httpResult.ok) {
                return httpResult;
            }

            if (response.statusCode >= 400 &&
                response.statusCode < 500) {

                out.clear();
                return Result::successResult(
                    "No entitlements are attached to this license.");
            }

            if (response.statusCode >= 500) {
                return Result::failure(
                    ErrorCode::ServerError,
                    "Keygen server returned a server error.");
            }

            try {
                const auto json =
                    nlohmann::json::parse(response.body);

                out = parseEntitlements(json);
                return Result::successResult(
                    "Entitlements fetched successfully.");
            }
            catch (const nlohmann::json::exception&) {
                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Keygen server returned invalid JSON.");
            }
        }

        std::string mapValidationCode(
            const nlohmann::json& meta,
            ErrorCode& errorCode) {

            if (!meta.contains("code") || !meta["code"].is_string()) {
                errorCode = ErrorCode::InvalidResponse;
                return "Keygen validation response is missing a valid code.";
            }

            const std::string code = meta["code"].get<std::string>();

            if (code == "EXPIRED") {
                errorCode = ErrorCode::LicenseExpired;
                return "License has expired.";
            }

            if (code == "SUSPENDED") {
                errorCode = ErrorCode::LicenseSuspended;
                return "License is suspended.";
            }

            if (code == "VALID") {
                errorCode = ErrorCode::None;
                return {};
            }

            if (code == "OVERDUE") {
                errorCode = ErrorCode::LicenseOverdue;
                return "License check-in is overdue.";
            }

            if (code == "NO_MACHINES" ||
                code == "TOO_MANY_MACHINES" ||
                code == "TOO_MANY_CORES" ||
                code == "TOO_MUCH_MEMORY" ||
                code == "TOO_MUCH_DISK" ||
                code == "TOO_MANY_PROCESSES" ||
                code == "TOO_MANY_USERS") {

                errorCode = ErrorCode::InvalidLicense;
                return "License validation failed.";
            }

            if (code == "FINGERPRINT_SCOPE_REQUIRED") {
                errorCode = ErrorCode::InvalidLicense;
                return "License requires machine activation (fingerprint scope).";
            }

            if (code == "FINGERPRINT_SCOPE_MISMATCH") {
                errorCode = ErrorCode::InvalidLicense;
                return "License is already activated on another machine.";
            }

            errorCode = ErrorCode::InvalidLicense;
            return "License validation failed.";
        }

        struct ValidationResult {
            Result result;
            std::string licenseId;
            std::string licenseExpiry;
        };

        ValidationResult validateLicense(
            IHttpClient& httpClient,
            const Config& config,
            const std::string& licenseKey,
            const std::string& fingerprint) {

            if (licenseKey.empty()) {
                return {
                    Result::failure(
                        ErrorCode::InvalidLicense,
                        "License key must not be empty."),
                    {}
                };
            }

            const auto url = buildValidationUrl(config);

            nlohmann::json requestMeta = {
                {"key", licenseKey}
            };

            if (!fingerprint.empty()) {
                requestMeta["scope"] = {
                    {"fingerprint", fingerprint}
                };
            }

            nlohmann::json requestJson = {
                {"meta", requestMeta}
            };

            const std::string requestBody = requestJson.dump();

            HttpResponse response;

            const Result httpResult =
                httpClient.post(url, requestBody, response);

            if (!httpResult.ok) {
                return { httpResult, {} };
            }

            if (response.statusCode >= 500) {
                return {
                    Result::failure(
                        ErrorCode::ServerError,
                        "Keygen server returned a server error."),
                    {}
                };
            }

            try {
                const auto json =
                    nlohmann::json::parse(response.body);

                if (!json.contains("meta") ||
                    !json["meta"].is_object()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen response is missing meta."),
                        {}
                    };
                }

                const auto& meta = json["meta"];

                // A strict license reports NO_MACHINE when the license is valid but
                // this fingerprint has no machine yet — this is the expected state
                // before activation, not an error.
                if (meta.contains("code") &&
                    meta["code"].is_string() &&
                    meta["code"].get<std::string>() == "NO_MACHINE") {

                    std::string licenseId;
                    if (json.contains("data") &&
                        json["data"].is_object() &&
                        json["data"].contains("id") &&
                        json["data"]["id"].is_string()) {

                        licenseId = json["data"]["id"].get<std::string>();
                    }

                    return {
                        Result::successResult(
                            "License is valid; machine activation required."),
                        licenseId,
                        extractLicenseExpiry(json)
                    };
                }

                if (!meta.contains("valid") ||
                    !meta["valid"].is_boolean()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen response is missing meta.valid."),
                        {}
                    };
                }

                ErrorCode mappedError = ErrorCode::Unknown;

                const std::string mappedMessage =
                    mapValidationCode(meta, mappedError);

                if (mappedError != ErrorCode::None) {
                    return {
                        Result::failure(
                            mappedError,
                            mappedMessage),
                        {}
                    };
                }

                if (!meta["valid"].get<bool>()) {
                    return {
                        Result::failure(
                            ErrorCode::InvalidLicense,
                            "License validation failed."),
                        {}
                    };
                }

                if (!json.contains("data") ||
                    !json["data"].is_object()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen validation response is missing data."),
                        {}
                    };
                }

                const auto& data = json["data"];

                if (!data.contains("id") ||
                    !data["id"].is_string() ||
                    data["id"].get<std::string>().empty()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen validation response is missing license id."),
                        {}
                    };
                }

                return {
                    Result::successResult(
                        "License validation succeeded."),
                    data["id"].get<std::string>(),
                    extractLicenseExpiry(json)
                };
            }
            catch (const nlohmann::json::exception&) {
                return {
                    Result::failure(
                        ErrorCode::InvalidResponse,
                        "Keygen server returned invalid JSON."),
                    {}
                };
            }
        }

        // Machine URL helper
        std::string buildMachineUrl(const Config& config) {
            const auto host = normalizeHost(config.host);

            return host +
                "/v1/accounts/" +
                config.accountId +
                "/machines";
        }

        // activation request helper
        struct ActivationResult {
            Result result;
            std::string machineId;
        };

        ActivationResult createMachine(
            IHttpClient& httpClient,
            const Config& config,
            const std::string& licenseKey,
            const std::string& licenseId,
            const std::string& fingerprint) {

            nlohmann::json requestJson = {
                {
                    "data",
                    {
                        {"type", "machines"},
                        {
                            "attributes",
                            {
                                {"fingerprint", fingerprint}
                            }
                        },
                        {
                            "relationships",
                            {
                                {
                                    "license",
                                    {
                                        {
                                            "data",
                                            {
                                                {"type", "licenses"},
                                                {"id", licenseId}
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            };

            HttpResponse response;

            const HttpHeaders headers{
                "Authorization: License " + licenseKey
            };

            const Result httpResult =
                httpClient.post(
                    buildMachineUrl(config),
                    requestJson.dump(),
                    response,
                    headers);

            if (!httpResult.ok) {
                return { httpResult, {} };
            }

            if (response.statusCode >= 500) {
                return {
                    Result::failure(
                        ErrorCode::ServerError,
                        "Keygen server returned a server error."),
                    {}
                };
            }

            if (response.statusCode < 200 ||
                response.statusCode >= 300) {

                return {
                    Result::failure(
                        ErrorCode::ActivationFailed,
                        "Keygen machine activation request failed."),
                    {}
                };
            }

            try {
                const auto json =
                    nlohmann::json::parse(response.body);

                if (!json.contains("data") ||
                    !json["data"].is_object()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine response is missing data."),
                        {}
                    };
                }

                const auto& data = json["data"];

                if (!data.contains("id") ||
                    !data["id"].is_string() ||
                    data["id"].get<std::string>().empty()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine response is missing machine id."),
                        {}
                    };
                }

                if (!data.contains("type") ||
                    !data["type"].is_string() ||
                    data["type"].get<std::string>() != "machines") {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine response has an invalid type."),
                        {}
                    };
                }

                if (!data.contains("attributes") ||
                    !data["attributes"].is_object()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine response is missing attributes."),
                        {}
                    };
                }

                const auto& attributes = data["attributes"];

                if (!attributes.contains("fingerprint") ||
                    !attributes["fingerprint"].is_string() ||
                    attributes["fingerprint"].get<std::string>().empty()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine response is missing fingerprint."),
                        {}
                    };
                }

                return {
                    Result::successResult(
                        "Machine activation succeeded."),
                    data["id"].get<std::string>()
                };
            }
            catch (const nlohmann::json::exception&) {
                return {
                    Result::failure(
                        ErrorCode::InvalidResponse,
                        "Keygen server returned invalid JSON."),
                    {}
                };
            }
        }

        struct MachineFileCheckoutResult {
            Result result;
            std::string machineFile;
        };

        MachineFileCheckoutResult checkoutMachineFile(
            IHttpClient& httpClient,
            const Config& config,
            const std::string& licenseKey,
            const std::string& machineId) {

            const auto host = normalizeHost(config.host);

            const std::string url =
                host +
                "/v1/accounts/" +
                config.accountId +
                "/machines/" +
                machineId +
                "/actions/check-out"
                "?algorithm=aes-256-gcm%2Bed25519";

            HttpResponse response;

            const HttpHeaders headers{
                "Authorization: License " + licenseKey,
                "Accept: application/vnd.api+json"
            };

            const Result httpResult =
                httpClient.post(
                    url,
                    "",
                    response,
                    headers);

            if (!httpResult.ok) {
                return { httpResult, {} };
            }

            if (response.statusCode >= 500) {
                return {
                    Result::failure(
                        ErrorCode::ServerError,
                        "Keygen server returned a server error."),
                    {}
                };
            }

            if (response.statusCode < 200 ||
                response.statusCode >= 300) {

                return {
                    Result::failure(
                        ErrorCode::ActivationFailed,
                        "Keygen machine checkout request failed."),
                    {}
                };
            }

            try {
                const auto json =
                    nlohmann::json::parse(response.body);

                if (!json.contains("data") ||
                    !json["data"].is_object()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine checkout response is missing data."),
                        {}
                    };
                }

                const auto& data = json["data"];

                if (!data.contains("type") ||
                    !data["type"].is_string() ||
                    data["type"].get<std::string>() != "machine-files") {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine checkout response has an invalid type."),
                        {}
                    };
                }

                if (!data.contains("attributes") ||
                    !data["attributes"].is_object()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine checkout response is missing attributes."),
                        {}
                    };
                }

                const auto& attributes =
                    data["attributes"];

                if (!attributes.contains("certificate") ||
                    !attributes["certificate"].is_string()) {

                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine checkout response is missing certificate."),
                        {}
                    };
                }

                const std::string machineFile =
                    attributes["certificate"].get<std::string>();

                if (machineFile.empty()) {
                    return {
                        Result::failure(
                            ErrorCode::InvalidResponse,
                            "Keygen machine checkout returned an empty certificate."),
                        {}
                    };
                }

                return {
                    Result::successResult(
                        "Machine file checkout succeeded."),
                    machineFile
                };
            }
            catch (const nlohmann::json::exception&) {
                return {
                    Result::failure(
                        ErrorCode::InvalidResponse,
                        "Keygen server returned invalid JSON."),
                    {}
                };
            }
        }

        LocalLicenseState makeLocalLicenseState(
            const std::string& licenseId,
            const std::string& licenseKey,
            const std::string& machineId,
            const std::string& machineFingerprint,
            const std::string& machineFile,
            const std::string& licenseExpiry,
            const std::vector<std::string>& entitlements) {

            return LocalLicenseState{
                .licenseId = licenseId,
                .licenseKey = licenseKey,
                .machineId = machineId,
                .machineFingerprint = machineFingerprint,
                .machineFile = machineFile,
                .licenseExpiry = licenseExpiry,
                .entitlements = entitlements
            };
        }

    } // namespace

    class Client::Impl {
    public:
        explicit Impl(Config config)
            : config_(std::move(config)),
            http_(config_.timeoutSeconds),
            httpClient_(&http_) {

            const auto path =
                config_.localLicensePath.empty()
                ? defaultLocalLicensePath()
                : config_.localLicensePath;

            localLicensePath_ = path;

            if (!path.empty()) {
                localStore_ =
                    std::make_unique<FileLocalLicenseStore>(
                        path);
            }
        }

        Impl(
            Config config,
            IHttpClient& httpClient)
            : config_(std::move(config)),
            http_(config_.timeoutSeconds),
            httpClient_(&httpClient) {

            const auto path =
                config_.localLicensePath.empty()
                ? defaultLocalLicensePath()
                : config_.localLicensePath;

            localLicensePath_ = path;

            if (!path.empty()) {
                localStore_ =
                    std::make_unique<FileLocalLicenseStore>(
                        path);
            }
        }

        Impl(
            Config config,
            IHttpClient& httpClient,
            std::unique_ptr<ILocalLicenseStore> localStore)
            : config_(std::move(config)),
            http_(config_.timeoutSeconds),
            httpClient_(&httpClient),
            localStore_(std::move(localStore)) {
            localLicensePath_ =
                config_.localLicensePath.empty()
                ? defaultLocalLicensePath()
                : config_.localLicensePath;
        }

        Config config_;
        WinHttpClient http_;
        IHttpClient* httpClient_;

        std::unique_ptr<ILocalLicenseStore> localStore_;

        bool hasLocalLicense{ false };

        std::string licenseId;
        std::string licenseKey;
        std::string machineId;
        std::string machineFingerprint;
        std::string machineFile;
        std::string machineFileExpiry;
        std::string licenseExpiry_;
        std::vector<std::string> entitlements_;
        std::filesystem::path localLicensePath_;
    };

    Client::Client(Config config)
        : impl_(new Impl(std::move(config))) {}

    Client::Client(Config config, IHttpClient& httpClient)
        : impl_(new Impl(std::move(config), httpClient)) {}

    Client::Client(
        Config config,
        IHttpClient& httpClient,
        std::unique_ptr<ILocalLicenseStore> localStore)
        : impl_(
            new Impl(
                std::move(config),
                httpClient,
                std::move(localStore))) {}

    Client::~Client() {
        delete impl_;
    }

    Client::Client(Client&& other) noexcept : impl_(other.impl_) {
        other.impl_ = nullptr;
    }

    Client& Client::operator=(Client&& other) noexcept {
        if (this != &other) {
            delete impl_;
            impl_ = other.impl_;
            other.impl_ = nullptr;
        }
        return *this;
    }

    Result Client::loadLocalLicense() {

        if (!impl_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Client is not initialized.");
        }

        if (!impl_->localStore_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Local license store is not configured.");
        }

        LocalLicenseState state;

        const Result loadResult =
            impl_->localStore_->load(state);

        if (!loadResult.ok) {

            if (loadResult.error ==
                ErrorCode::LocalStateNotFound) {

                impl_->licenseId.clear();
                impl_->licenseKey.clear();
                impl_->machineId.clear();
                impl_->machineFingerprint.clear();
                impl_->machineFile.clear();
                impl_->machineFileExpiry.clear();
                impl_->licenseExpiry_.clear();
                impl_->hasLocalLicense = false;

                return Result::successResult(
                    "No local license state found.");
            }

            return loadResult;
        }

        if (!state.isValid()) {
            return Result::failure(
                ErrorCode::LocalStorageError,
                "Local license state is invalid.");
        }

        impl_->licenseId =
            state.licenseId;

        impl_->licenseKey =
            state.licenseKey;

        impl_->machineId =
            state.machineId;

        impl_->machineFingerprint =
            state.machineFingerprint;

        impl_->machineFile =
            state.machineFile;

        impl_->machineFileExpiry.clear();
        impl_->licenseExpiry_ = state.licenseExpiry;
        impl_->entitlements_ = state.entitlements;
        impl_->hasLocalLicense = true;

        return Result::successResult(
            "Local license state loaded successfully.");
    }

    Result Client::validateOnline(
        const std::string& licenseKey) {

        if (!impl_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Client is not initialized.");
        }

        if (!validConfig(impl_->config_)) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "host must use HTTPS, accountId must be set, and timeout must be positive.");
        }

        std::string fingerprint;
        (void)MachineIdentity::fingerprint(fingerprint); // best-effort; empty on failure

        const auto validation =
            validateLicense(
                *impl_->httpClient_,
                impl_->config_,
                licenseKey,
                fingerprint);

        if (validation.result.ok) {
            impl_->licenseExpiry_ = validation.licenseExpiry;
        }

        return validation.result;
    }

    Result Client::activate(
        const std::string& licenseKey) {

        if (!impl_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Client is not initialized.");
        }

        if (!validConfig(impl_->config_)) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "host must use HTTPS, accountId must be set, and timeout must be positive.");
        }

        std::string fingerprint;

        const Result fingerprintResult =
            MachineIdentity::fingerprint(fingerprint);

        if (!fingerprintResult.ok) {
            return fingerprintResult;
        }

        const auto validation =
            validateLicense(
                *impl_->httpClient_,
                impl_->config_,
                licenseKey,
                fingerprint);

        if (!validation.result.ok) {
            return validation.result;
        }

        const auto activation =
            createMachine(
                *impl_->httpClient_,
                impl_->config_,
                licenseKey,
                validation.licenseId,
                fingerprint);

        if (!activation.result.ok) {
            return activation.result;
        }

        const auto checkout =
            checkoutMachineFile(
                *impl_->httpClient_,
                impl_->config_,
                licenseKey,
                activation.machineId);

        if (!checkout.result.ok) {
            return checkout.result;
        }

        const LocalLicenseState localState =
            makeLocalLicenseState(
                validation.licenseId,
                licenseKey,
                activation.machineId,
                fingerprint,
                checkout.machineFile,
                validation.licenseExpiry,
                impl_->entitlements_);

        if (!localState.isValid()) {
            return Result::failure(
                ErrorCode::LocalStorageError,
                "Failed to create valid local license state.");
        }

        if (!impl_->localStore_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Local license store is not configured.");
        }

        const Result saveResult =
            impl_->localStore_->save(localState);

        if (!saveResult.ok) {
            return saveResult;
        }

        impl_->licenseId = localState.licenseId;
        impl_->licenseKey = localState.licenseKey;
        impl_->machineId = localState.machineId;
        impl_->machineFingerprint = localState.machineFingerprint;
        impl_->machineFile = localState.machineFile;
        impl_->licenseExpiry_ = validation.licenseExpiry;
        impl_->hasLocalLicense = true;

        (void)refreshEntitlements();

        return activation.result;
    }


    Result Client::verifyOffline() {
        if (!impl_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Client is not initialized.");
        }

        if (!impl_->hasLocalLicense) {
            const Result loadResult = loadLocalLicense();

            if (!loadResult.ok) {
                return loadResult;
            }
        }

        if (!impl_->hasLocalLicense) {
            return Result::failure(
                ErrorCode::OfflineDataMissing,
                "No local license state is available.");
        }

        if (impl_->machineFile.empty()) {
            return Result::failure(
                ErrorCode::OfflineDataMissing,
                "Local machine file is missing.");
        }

        std::string verifiedPayload;

        const Result verificationResult =
            MachineFileVerifier::verify(
                impl_->machineFile,
                impl_->config_.accountPublicKey,
                impl_->licenseKey,
                impl_->machineFingerprint,
                verifiedPayload);

        if (!verificationResult.ok) {
            return verificationResult;
        }

        nlohmann::json payload;

        try {
            payload = nlohmann::json::parse(verifiedPayload);
        }
        catch (const nlohmann::json::exception&) {
            return Result::failure(
                ErrorCode::OfflineVerificationFailed,
                "Verified machine file payload could not be parsed.");
        }

        const std::string payloadMachineId =
            payload["data"]["id"].get<std::string>();

        if (payloadMachineId != impl_->machineId) {
            return Result::failure(
                ErrorCode::OfflineVerificationFailed,
                "Machine file does not match the locally activated machine.");
        }

        if (payload.contains("meta") &&
            payload["meta"].is_object() &&
            payload["meta"].contains("expiry") &&
            payload["meta"]["expiry"].is_string()) {

            impl_->machineFileExpiry =
                payload["meta"]["expiry"].get<std::string>();
        }
        else {
            impl_->machineFileExpiry.clear();
        }

        return Result::successResult(
            "Offline machine file verification succeeded.");
    }

    Result Client::deactivate() {
        if (!impl_->hasLocalLicense) {
            return Result::failure(
                ErrorCode::InvalidLicense,
                "No active local license.");
        }

        if (impl_->machineId.empty()) {
            return Result::failure(
                ErrorCode::InvalidResponse,
                "Local machine ID is missing.");
        }

        if (impl_->licenseKey.empty()) {
            return Result::failure(
                ErrorCode::InvalidLicense,
                "Local license key is missing.");
        }

        const std::string url =
            buildMachineUrl(impl_->config_) + "/" + impl_->machineId;

        HttpResponse response;

        const HttpHeaders headers = {
            "Authorization: License " + impl_->licenseKey
        };

        const Result httpResult =
            impl_->httpClient_->deleteResource(
                url,
                response,
                headers);

        if (!httpResult.ok) {
            return httpResult;
        }

        if (response.statusCode != 204) {
            return Result::failure(
                ErrorCode::InvalidResponse,
                "Unexpected response status code");
        }

        const auto removeResult = impl_->localStore_->remove();

        // Remote deactivation has already succeeded.
        // Therefore the in-memory state must be cleared regardless of
        // whether removing the local persisted state succeeds.
        impl_->machineId.clear();
        impl_->licenseKey.clear();
        impl_->licenseId.clear();
        impl_->machineFingerprint.clear();
        impl_->machineFile.clear();
        impl_->machineFileExpiry.clear();
        impl_->licenseExpiry_.clear();
        impl_->entitlements_.clear();
        impl_->hasLocalLicense = false;

        if (!removeResult.ok) {
            return removeResult;
        }
        return Result::successResult(
            "Machine deactivation succeeded.");
    }

    Result Client::renewMachineFile() {
        if (!impl_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Client is not initialized.");
        }

        if (!validConfig(impl_->config_)) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "host must use HTTPS, accountId must be set, and timeout must be positive.");
        }

        if (!impl_->hasLocalLicense) {
            const Result loadResult = loadLocalLicense();
            if (!loadResult.ok) {
                return loadResult;
            }
        }

        if (!impl_->hasLocalLicense) {
            return Result::failure(
                ErrorCode::LocalStateNotFound,
                "No local license state is available. Activate first.");
        }

        std::string fingerprint;

        const Result fingerprintResult =
            MachineIdentity::fingerprint(fingerprint);

        if (!fingerprintResult.ok) {
            return fingerprintResult;
        }

        // Re-validate online (with the fingerprint scope) so expiry / suspension /
        // revocation are caught here; this also refreshes the license expiry.
        const auto validation =
            validateLicense(
                *impl_->httpClient_,
                impl_->config_,
                impl_->licenseKey,
                fingerprint);

        if (!validation.result.ok) {
            return validation.result;
        }

        // Check out a fresh machine file against the existing machine, renewing the
        // machine-file TTL. If the machine was deleted server-side this fails with
        // ActivationFailed and the caller should prompt for re-activation.
        const auto checkout =
            checkoutMachineFile(
                *impl_->httpClient_,
                impl_->config_,
                impl_->licenseKey,
                impl_->machineId);

        if (!checkout.result.ok) {
            return checkout.result;
        }

        impl_->machineFile = checkout.machineFile;
        impl_->machineFileExpiry.clear();
        impl_->licenseExpiry_ = validation.licenseExpiry;

        if (!impl_->localStore_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Local license store is not configured.");
        }

        const LocalLicenseState state =
            makeLocalLicenseState(
                impl_->licenseId,
                impl_->licenseKey,
                impl_->machineId,
                impl_->machineFingerprint,
                impl_->machineFile,
                impl_->licenseExpiry_,
                impl_->entitlements_);

        const Result saveResult =
            impl_->localStore_->save(state);

        if (!saveResult.ok) {
            return saveResult;
        }

        (void)refreshEntitlements();

        return Result::successResult(
            "Machine file renewed successfully.");
    }

    std::string Client::exportMachineFile() const {
        return impl_ ? impl_->machineFile : std::string{};
    }

    Result Client::importMachineFile(const std::string& machineFile) {
        if (!impl_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Client is not initialized.");
        }

        if (machineFile.empty()) {
            return Result::failure(
                ErrorCode::InvalidLicense,
                "Machine file must not be empty.");
        }

        if (!impl_->hasLocalLicense) {
            return Result::failure(
                ErrorCode::LocalStateNotFound,
                "No local license state is available. Load or activate first.");
        }

        if (!impl_->localStore_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Local license store is not configured.");
        }

        impl_->machineFile = machineFile;
        impl_->machineFileExpiry.clear();

        const LocalLicenseState state =
            makeLocalLicenseState(
                impl_->licenseId,
                impl_->licenseKey,
                impl_->machineId,
                impl_->machineFingerprint,
                impl_->machineFile,
                impl_->licenseExpiry_,
                impl_->entitlements_);

        const Result saveResult =
            impl_->localStore_->save(state);

        if (!saveResult.ok) {
            return saveResult;
        }

        return Result::successResult(
            "Machine file imported successfully.");
    }

    std::string Client::licenseId() const {
        return impl_ ? impl_->licenseId : std::string{};
    }

    std::string Client::licenseExpiry() const {
        return impl_ ? impl_->licenseExpiry_ : std::string{};
    }

    std::string Client::machineFileExpiry() const {
        return impl_ ? impl_->machineFileExpiry : std::string{};
    }

    std::string Client::localLicensePath() const {
        return impl_ ? pathToUtf8(impl_->localLicensePath_) : std::string{};
    }

    Result Client::refreshEntitlements() {
        if (!impl_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Client is not initialized.");
        }

        if (!impl_->hasLocalLicense) {
            const Result loadResult = loadLocalLicense();
            if (!loadResult.ok) {
                return loadResult;
            }
        }

        if (!impl_->hasLocalLicense) {
            return Result::failure(
                ErrorCode::LocalStateNotFound,
                "No local license state is available. Activate first.");
        }

        std::vector<std::string> fetched;

        const Result fetchResult =
            fetchEntitlements(
                *impl_->httpClient_,
                impl_->config_,
                impl_->licenseId,
                impl_->licenseKey,
                fetched);

        if (!fetchResult.ok) {
            return fetchResult;
        }

        impl_->entitlements_ = std::move(fetched);

        if (!impl_->localStore_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Local license store is not configured.");
        }

        const LocalLicenseState state =
            makeLocalLicenseState(
                impl_->licenseId,
                impl_->licenseKey,
                impl_->machineId,
                impl_->machineFingerprint,
                impl_->machineFile,
                impl_->licenseExpiry_,
                impl_->entitlements_);

        const Result saveResult =
            impl_->localStore_->save(state);

        if (!saveResult.ok) {
            return saveResult;
        }

        return Result::successResult(
            "Entitlements refreshed successfully.");
    }

    std::vector<std::string> Client::entitlements() const {
        return impl_ ? impl_->entitlements_ : std::vector<std::string>{};
    }

    bool Client::hasEntitlement(const std::string& code) const {
        if (!impl_) {
            return false;
        }

        for (const auto& existing : impl_->entitlements_) {
            if (existing == code) {
                return true;
            }
        }

        return false;
    }

    bool Client::hasLocalLicense() const noexcept {
        return impl_->hasLocalLicense;
    }

} // namespace KeygenSDK
