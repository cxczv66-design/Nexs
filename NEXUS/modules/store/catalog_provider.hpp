#pragma once

#include "../../source/core/nexus_types.hpp"
#include "../../source/network/network_engine.hpp"
#include "../../source/storage/storage_engine.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;

enum class CatalogOrigin : u8 {
    LocalDemonstration = 0,
    RemoteAuthorized = 1
};

enum class StoreContentType : u8 {
    HomebrewApp = 0,
    Utility = 1,
    ThemePack = 2,
    DemoPackage = 3
};

enum class InstallRequirement : u8 {
    LocalDemoMetadataOnly = 0,
    ManualPkgViaPkgCenter = 1,
    ArchiveExtractToHdd0 = 2,
    InternalThemeApply = 3
};

enum class AvailabilityState : u8 {
    LocalDemoOnly = 0,
    RemoteAvailable = 1,
    OfflineUnavailable = 2,
    Unsupported = 3
};

struct StoreCatalogItem {
    std::string id;
    std::string title;
    std::string subtitle;
    std::string category;
    std::string version;
    std::string compatibility;
    u64 sizeBytes{0};
    std::string sourceAttribution;
    std::string license;
    std::string description;
    std::string artworkPath;
    std::string packageUrl;
    std::string sha256;
    StoreContentType contentType{StoreContentType::HomebrewApp};
    InstallRequirement installRequirement{InstallRequirement::LocalDemoMetadataOnly};
    AvailabilityState availability{AvailabilityState::LocalDemoOnly};
    CatalogOrigin origin{CatalogOrigin::LocalDemonstration};
    bool featured{false};

    bool isDemoEntry() const noexcept {
        return origin == CatalogOrigin::LocalDemonstration;
    }

    bool hasDownloadDelivery() const noexcept {
        return !packageUrl.empty() && availability == AvailabilityState::RemoteAvailable;
    }
};

struct StoreCatalogDocument {
    std::string catalogName;
    std::string sourceLabel;
    CatalogOrigin origin{CatalogOrigin::LocalDemonstration};
    std::vector<StoreCatalogItem> items;
};

class ICatalogProvider {
public:
    virtual ~ICatalogProvider() noexcept = default;
    virtual Result loadCatalog(StoreCatalogDocument& outDoc, ErrorLog* log = nullptr) noexcept = 0;
    virtual const char* providerName() const noexcept = 0;
};

class LocalDemoCatalogProvider final : public ICatalogProvider {
public:
    LocalDemoCatalogProvider(const StorageEngine& storage, std::string relativePath) noexcept;

    Result loadCatalog(StoreCatalogDocument& outDoc, ErrorLog* log = nullptr) noexcept override;
    const char* providerName() const noexcept override { return "LocalDemoCatalogProvider"; }

    static void buildBuiltInDemoCatalog(StoreCatalogDocument& outDoc);

private:
    const StorageEngine& m_storage;
    std::string m_relativePath;
};

class RemoteCatalogProvider final : public ICatalogProvider {
public:
    RemoteCatalogProvider(NetworkEngine& network, std::string catalogUrl) noexcept;

    Result loadCatalog(StoreCatalogDocument& outDoc, ErrorLog* log = nullptr) noexcept override;
    const char* providerName() const noexcept override { return "RemoteCatalogProvider"; }

    const std::string& catalogUrl() const noexcept { return m_catalogUrl; }

private:
    NetworkEngine& m_network;
    std::string m_catalogUrl;
};

class CatalogJsonParser {
public:
    static constexpr std::size_t kMaxCatalogJsonBytes = 4u * 1024u * 1024u;
    static constexpr std::size_t kMaxCatalogItems = 4096u;

    static Result parseStoreCatalog(const std::string& jsonText,
                                    CatalogOrigin defaultOrigin,
                                    StoreCatalogDocument& outDoc,
                                    ErrorLog* log = nullptr) noexcept;
};

} // namespace nexus
