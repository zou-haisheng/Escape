#pragma once

#include <string>
#include <vector>

namespace KeygenSDK {

    struct LocalLicenseState {
        std::string licenseId;
        std::string licenseKey;
        std::string machineId;
        std::string machineFingerprint;
        std::string machineFile;
        std::string licenseExpiry;
        std::vector<std::string> entitlements;

        [[nodiscard]] bool isValid() const noexcept {
            return !licenseId.empty() &&
                !licenseKey.empty() &&
                !machineId.empty() &&
                !machineFingerprint.empty();
        }
    };

} // namespace KeygenSDK