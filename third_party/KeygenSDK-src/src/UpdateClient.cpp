#include "KeygenSDK/UpdateClient.h"

#include <cctype>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "KeygenSDK/HttpClient.h"
#include "KeygenSDK/UpdateVerifier.h"
#include "KeygenSDK/WinHttpClient.h"

namespace KeygenSDK {
namespace {

    std::string normalizeHost(const std::string& host) {
        if (host.empty()) {
            return "https://api.keygen.sh";
        }
        std::string result = host;
        while (!result.empty() && result.back() == '/') {
            result.pop_back();
        }
        return result;
    }

    bool parseRelease(const nlohmann::json& json, ReleaseInfo& release) {
        if (!json.contains("data") || !json["data"].is_object()) {
            return false;
        }

        const auto& data = json["data"];

        if (data.contains("id") && data["id"].is_string()) {
            release.id = data["id"].get<std::string>();
        }

        if (!data.contains("attributes") ||
            !data["attributes"].is_object()) {

            return false;
        }

        const auto& attrs = data["attributes"];

        if (attrs.contains("version") && attrs["version"].is_string()) {
            release.version = attrs["version"].get<std::string>();
        }
        if (attrs.contains("name") && attrs["name"].is_string()) {
            release.name = attrs["name"].get<std::string>();
        }
        if (attrs.contains("description") &&
            attrs["description"].is_string()) {

            release.description = attrs["description"].get<std::string>();
        }
        if (attrs.contains("channel") && attrs["channel"].is_string()) {
            release.channel = attrs["channel"].get<std::string>();
        }
        if (attrs.contains("tag") && attrs["tag"].is_string()) {
            release.tag = attrs["tag"].get<std::string>();
        }

        return !release.version.empty();
    }

    std::vector<ArtifactInfo> parseArtifacts(const nlohmann::json& array) {
        std::vector<ArtifactInfo> result;

        if (!array.is_array()) {
            return result;
        }

        for (const auto& item : array) {
            if (!item.is_object() ||
                !item.contains("attributes") ||
                !item["attributes"].is_object()) {

                continue;
            }

            ArtifactInfo a;

            if (item.contains("id") && item["id"].is_string()) {
                a.id = item["id"].get<std::string>();
            }

            const auto& attrs = item["attributes"];

            if (attrs.contains("filename") && attrs["filename"].is_string()) {
                a.filename = attrs["filename"].get<std::string>();
            }
            if (attrs.contains("filetype") && attrs["filetype"].is_string()) {
                a.filetype = attrs["filetype"].get<std::string>();
            }
            if (attrs.contains("filesize") &&
                attrs["filesize"].is_number_unsigned()) {

                a.filesize = attrs["filesize"].get<std::uint64_t>();
            }
            if (attrs.contains("platform") && attrs["platform"].is_string()) {
                a.platform = attrs["platform"].get<std::string>();
            }
            if (attrs.contains("arch") && attrs["arch"].is_string()) {
                a.arch = attrs["arch"].get<std::string>();
            }
            if (attrs.contains("signature") && attrs["signature"].is_string()) {
                a.signature = attrs["signature"].get<std::string>();
            }
            if (attrs.contains("checksum") && attrs["checksum"].is_string()) {
                a.checksum = attrs["checksum"].get<std::string>();
            }

            result.push_back(std::move(a));
        }

        return result;
    }

    std::string lower(std::string s) {
        for (auto& c : s) {
            c = static_cast<char>(
                std::tolower(static_cast<unsigned char>(c)));
        }
        return s;
    }

    std::string normalizePlatform(const std::string& s) {
        const std::string v = lower(s);

        if (v == "win" || v == "win32" || v == "win64" ||
            v == "windows") {

            return "windows";
        }
        if (v == "macos" || v == "mac" || v == "osx" ||
            v == "darwin") {

            return "darwin";
        }
        if (v == "linux") {
            return "linux";
        }
        return v;
    }

    std::string normalizeArch(const std::string& s) {
        const std::string v = lower(s);

        if (v == "x86_64" || v == "x64" || v == "amd64") {
            return "amd64";
        }
        if (v == "aarch64" || v == "arm64") {
            return "arm64";
        }
        if (v == "i386" || v == "x86" || v == "ia32" ||
            v == "386") {

            return "386";
        }
        return v;
    }

    bool platformMatches(
        const std::string& published,
        const std::string& want) {

        return normalizePlatform(published) == normalizePlatform(want);
    }

    bool archMatches(
        const std::string& published,
        const std::string& want) {

        return normalizeArch(published) == normalizeArch(want);
    }

    const ArtifactInfo* pickArtifact(
        const std::vector<ArtifactInfo>& artifacts,
        const std::string& platform,
        const std::string& arch) {

        for (const auto& a : artifacts) {
            if (!a.platform.empty() &&
                !platformMatches(a.platform, platform)) {

                continue;
            }
            if (!a.arch.empty() && !archMatches(a.arch, arch)) {
                continue;
            }
            return &a;
        }

        return nullptr;
    }

} // namespace

class UpdateClient::Impl {
public:
    explicit Impl(UpdateConfig config)
        : config_(std::move(config)),
          http_(config_.timeoutSeconds),
          httpClient_(&http_) {}

    Impl(UpdateConfig config, IHttpClient& httpClient)
        : config_(std::move(config)),
          http_(config_.timeoutSeconds),
          httpClient_(&httpClient) {}

    Result checkForUpdate(ReleaseInfo& release) {
        if (config_.accountId.empty() || config_.currentVersion.empty()) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "accountId and currentVersion are required.");
        }

        std::string url =
            normalizeHost(config_.host) +
            "/v1/accounts/" + config_.accountId +
            "/releases/" + config_.currentVersion +
            "/upgrade";

        bool hasQuery = false;
        const auto addQuery =
            [&](const std::string& key, const std::string& value) {
                if (value.empty()) {
                    return;
                }
                url += hasQuery ? '&' : '?';
                url += key;
                url += '=';
                url += value;
                hasQuery = true;
            };

        addQuery("product", config_.productId);
        addQuery("package", config_.package);
        addQuery("channel", config_.channel);

        const HttpHeaders headers = buildHeaders();

        HttpResponse response;
        const Result httpResult =
            httpClient_->get(url, response, headers);

        if (!httpResult.ok) {
            return httpResult;
        }

        if (response.statusCode == 204 ||
            response.statusCode == 404) {

            return Result::failure(
                ErrorCode::NoUpdateAvailable,
                "No update available; already at the latest version.");
        }

        if (response.statusCode == 401 ||
            response.statusCode == 403) {

            return Result::failure(
                ErrorCode::InvalidLicense,
                "Not authorized to access this release.");
        }

        if (response.statusCode >= 500) {
            return Result::failure(
                ErrorCode::ServerError,
                "Keygen server returned HTTP " +
                    std::to_string(response.statusCode) + ".");
        }

        if (response.statusCode < 200 ||
            response.statusCode >= 300) {

            return Result::failure(
                ErrorCode::InvalidResponse,
                "Keygen server returned HTTP " +
                    std::to_string(response.statusCode) + ".");
        }

        try {
            const auto json =
                nlohmann::json::parse(response.body);

            if (!parseRelease(json, release)) {
                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Keygen upgrade response is missing release data.");
            }

            std::vector<ArtifactInfo> artifacts;

            if (json.contains("included") &&
                json["included"].is_array()) {

                artifacts = parseArtifacts(json["included"]);
            }

            if (artifacts.empty()) {
                const Result listResult =
                    fetchArtifacts(release.id, artifacts);

                if (!listResult.ok) {
                    return listResult;
                }
            }

            const ArtifactInfo* picked =
                pickArtifact(
                    artifacts,
                    config_.platform,
                    config_.arch);

            if (picked == nullptr) {
                return Result::failure(
                    ErrorCode::InvalidResponse,
                    "Release has no artifact for the requested platform/arch.");
            }

            release.artifact = *picked;

            return Result::successResult(
                "Update available.");
        }
        catch (const nlohmann::json::exception&) {
            return Result::failure(
                ErrorCode::InvalidResponse,
                "Keygen upgrade response contains invalid JSON.");
        }
    }

    Result downloadUpdate(
        const ReleaseInfo& release,
        const std::filesystem::path& destination,
        const DownloadProgressCallback& onProgress,
        const std::function<bool()>& shouldCancel) {

        if (config_.accountId.empty()) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "accountId is required.");
        }

        std::string identifier = release.artifact.id;
        if (identifier.empty()) {
            identifier = release.artifact.filename;
        }
        if (identifier.empty()) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Release has no artifact id or filename to download.");
        }

        const std::string url =
            normalizeHost(config_.host) +
            "/v1/accounts/" + config_.accountId +
            "/artifacts/" + identifier;

        return httpClient_->download(
            url,
            buildHeaders(),
            destination,
            onProgress,
            shouldCancel);
    }

    Result verifyArtifact(
        const std::filesystem::path& file,
        const ReleaseInfo& release) {

        return UpdateVerifier::verifyArtifact(
            file, release.artifact, config_.publicKey);
    }

private:
    HttpHeaders buildHeaders() const {
        HttpHeaders headers = {
            "Accept: application/vnd.api+json"
        };
        if (!config_.licenseKey.empty()) {
            headers.push_back(
                "Authorization: License " + config_.licenseKey);
        }
        return headers;
    }

    Result fetchArtifacts(
        const std::string& releaseId,
        std::vector<ArtifactInfo>& out) {

        const std::string url =
            normalizeHost(config_.host) +
            "/v1/accounts/" + config_.accountId +
            "/releases/" + releaseId +
            "/artifacts";

        const HttpHeaders headers = buildHeaders();

        HttpResponse response;
        const Result httpResult =
            httpClient_->get(url, response, headers);

        if (!httpResult.ok) {
            return httpResult;
        }

        if (response.statusCode < 200 ||
            response.statusCode >= 300) {

            return Result::failure(
                ErrorCode::ServerError,
                "Keygen server returned HTTP " +
                    std::to_string(response.statusCode) + ".");
        }

        try {
            const auto json =
                nlohmann::json::parse(response.body);

            out = parseArtifacts(json["data"]);

            return Result::successResult();
        }
        catch (const nlohmann::json::exception&) {
            return Result::failure(
                ErrorCode::InvalidResponse,
                "Keygen artifacts response contains invalid JSON.");
        }
    }

    UpdateConfig config_;
    WinHttpClient http_;
    IHttpClient* httpClient_;
};

UpdateClient::UpdateClient(UpdateConfig config)
    : impl_(new Impl(std::move(config))) {}

UpdateClient::UpdateClient(UpdateConfig config, IHttpClient& httpClient)
    : impl_(new Impl(std::move(config), httpClient)) {}

UpdateClient::~UpdateClient() {
    delete impl_;
}

UpdateClient::UpdateClient(UpdateClient&& other) noexcept
    : impl_(other.impl_) {
    other.impl_ = nullptr;
}

UpdateClient& UpdateClient::operator=(UpdateClient&& other) noexcept {
    if (this != &other) {
        delete impl_;
        impl_ = other.impl_;
        other.impl_ = nullptr;
    }
    return *this;
}

Result UpdateClient::checkForUpdate(ReleaseInfo& release) {
    if (!impl_) {
        return Result::failure(
            ErrorCode::InvalidConfiguration,
            "Update client is not initialized.");
    }
    return impl_->checkForUpdate(release);
}

Result UpdateClient::downloadUpdate(
    const ReleaseInfo& release,
    const std::filesystem::path& destination,
    const DownloadProgressCallback& onProgress,
    const std::function<bool()>& shouldCancel) {

    if (!impl_) {
        return Result::failure(
            ErrorCode::InvalidConfiguration,
            "Update client is not initialized.");
    }
    return impl_->downloadUpdate(
        release, destination, onProgress, shouldCancel);
}

Result UpdateClient::verifyArtifact(
    const std::filesystem::path& file,
    const ReleaseInfo& release) {

    if (!impl_) {
        return Result::failure(
            ErrorCode::InvalidConfiguration,
            "Update client is not initialized.");
    }
    return impl_->verifyArtifact(file, release);
}

} // namespace KeygenSDK
