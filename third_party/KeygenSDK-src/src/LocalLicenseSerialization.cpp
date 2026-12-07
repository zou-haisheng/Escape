#include "KeygenSDK/LocalLicenseSerialization.h"

#include <nlohmann/json.hpp>
#include <utility>

namespace KeygenSDK {

    namespace {

        constexpr int kLegacyVersion = 1;
        constexpr int kVersion2 = 2;
        constexpr int kVersion3 = 3;
        constexpr int kCurrentVersion = 4;

    } // namespace

    Result LocalLicenseSerializer::serialize(
        const LocalLicenseState& state,
        std::string& output) {

        if (!state.isValid()) {
            return Result::failure(
                ErrorCode::InvalidResponse,
                "Local license state is invalid.");
        }

        try {
            const int version =
                state.machineFile.empty()
                ? kLegacyVersion
                : kCurrentVersion;

            nlohmann::json machine = {
                {"id", state.machineId},
                {"fingerprint", state.machineFingerprint}
            };

            if (version == kCurrentVersion) {
                machine["file"] = state.machineFile;
            }

            const nlohmann::json json = {
                {"version", version},
                {
                    "license",
                    {
                        {"id", state.licenseId},
                        {"key", state.licenseKey},
                        {"expiry", state.licenseExpiry},
                        {"entitlements", state.entitlements}
                    }
                },
                {"machine", std::move(machine)}
            };

            output = json.dump();

            return Result::successResult(
                "Local license state serialized successfully.");
        }
        catch (const nlohmann::json::exception&) {
            return Result::failure(
                ErrorCode::LocalStorageError,
                "Failed to serialize local license state.");
        }
    }

    Result LocalLicenseSerializer::deserialize(
        std::string_view input,
        LocalLicenseState& state) {

        try {
            const auto json =
                nlohmann::json::parse(input);

            if (!json.is_object()) {
                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Local license state must be a JSON object.");
            }

            if (!json.contains("version") ||
                !json["version"].is_number_integer()) {

                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Local license state is missing a valid version.");
            }

            const int version =
                json["version"].get<int>();

            if (version != kLegacyVersion &&
                version != kVersion2 &&
                version != kVersion3 &&
                version != kCurrentVersion) {

                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Unsupported local license state version.");
            }

            if (!json.contains("license") ||
                !json["license"].is_object()) {

                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Local license state is missing license.");
            }

            if (!json.contains("machine") ||
                !json["machine"].is_object()) {

                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Local license state is missing machine.");
            }

            const auto& license = json["license"];
            const auto& machine = json["machine"];

            if (!license.contains("id") ||
                !license["id"].is_string()) {

                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Local license state is missing license id.");
            }

            if (!license.contains("key") ||
                !license["key"].is_string()) {

                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Local license state is missing license key.");
            }

            if (!machine.contains("id") ||
                !machine["id"].is_string()) {

                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Local license state is missing machine id.");
            }

            if (!machine.contains("fingerprint") ||
                !machine["fingerprint"].is_string()) {

                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Local license state is missing machine fingerprint.");
            }

            LocalLicenseState parsedState{
                .licenseId = license["id"].get<std::string>(),
                .licenseKey = license["key"].get<std::string>(),
                .machineId = machine["id"].get<std::string>(),
                .machineFingerprint = machine["fingerprint"],
                .machineFile = {},
                .licenseExpiry = {},
                .entitlements = {}
            };

            if (license.contains("expiry") &&
                license["expiry"].is_string()) {

                parsedState.licenseExpiry =
                    license["expiry"].get<std::string>();
            }

            if (license.contains("entitlements") &&
                license["entitlements"].is_array()) {

                for (const auto& item : license["entitlements"]) {
                    if (item.is_string()) {
                        parsedState.entitlements.push_back(
                            item.get<std::string>());
                    }
                }
            }

            if (version == kVersion2 ||
                version == kVersion3 ||
                version == kCurrentVersion) {
                if (!machine.contains("file") ||
                    !machine["file"].is_string()) {

                    return Result::failure(
                        ErrorCode::InvalidResponse,
                        "Local license state is missing machine file.");
                }

                parsedState.machineFile =
                    machine["file"].get<std::string>();

                if (parsedState.machineFile.empty()) {
                    return Result::failure(
                        ErrorCode::InvalidResponse,
                        "Local license state contains an empty machine file.");
                }
            }

            if (!parsedState.isValid()) {
                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Local license state contains empty required fields.");
            }

            state = std::move(parsedState);

            return Result::successResult(
                "Local license state deserialized successfully.");
        }
        catch (const nlohmann::json::exception&) {
            return Result::failure(
                ErrorCode::InvalidResponse,
                "Local license state contains invalid JSON.");
        }
    }

} // namespace KeygenSDK