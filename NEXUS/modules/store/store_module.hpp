#pragma once

#include "../../source/core/nexus_types.hpp"
#include "../../source/network/download_job.hpp"
#include "../../source/network/network_engine.hpp"
#include "../../source/storage/storage_engine.hpp"
#include "catalog_provider.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;

enum class StoreCategoryFilter : u8 {
    All = 0,
    Homebrew = 1,
    Utilities = 2,
    Themes = 3,
    Demonstration = 4
};

enum class StoreSyncState : u8 {
    LocalDemoReady = 0,
    FetchingRemote = 1,
    RemoteReady = 2,
    OfflineFallback = 3,
    ErrorFallback = 4
};

class StoreModule {
public:
    StoreModule() noexcept = default;

    Result loadLocalDemo(const StorageEngine& storage, ErrorLog* log = nullptr) noexcept;
    Result loadFromJson(const std::string& jsonText,
                        CatalogOrigin defaultOrigin,
                        ErrorLog* log = nullptr) noexcept;

    void setRemoteCatalogUrl(const std::string& url) { m_remoteCatalogUrl = url; }
    const std::string& remoteCatalogUrl() const noexcept { return m_remoteCatalogUrl; }

    Result beginRemoteRefresh(NetworkEngine& net, ErrorLog* log = nullptr) noexcept;
    bool pollRemoteRefresh(NetworkEngine& net, ErrorLog* log = nullptr) noexcept;

    const StoreCatalogDocument& catalog() const noexcept { return m_doc; }
    const std::vector<StoreCatalogItem>& items() const noexcept { return m_doc.items; }
    StoreSyncState syncState() const noexcept { return m_syncState; }
    ErrorCode lastError() const noexcept { return m_lastError; }
    const std::string& statusMessage() const noexcept { return m_statusMessage; }

    std::vector<std::size_t> queryIndices(StoreCategoryFilter category,
                                          const std::string& searchQuery) const;
    std::size_t featuredItemIndex() const noexcept;

    Result queueDownloadForItem(std::size_t itemIndex,
                                DownloadQueue& queue,
                                NetworkEngine& net,
                                const StorageEngine& storage,
                                u32& outJobId,
                                ErrorLog* log = nullptr) noexcept;

    static const char* categoryFilterLocKey(StoreCategoryFilter f) noexcept;
    static const char* availabilityLocKey(AvailabilityState s) noexcept;
    static const char* installReqLocKey(InstallRequirement req) noexcept;
    static const char* contentTypeLocKey(StoreContentType t) noexcept;
    static const char* syncStateLocKey(StoreSyncState s) noexcept;
    static std::string originBadgeText(CatalogOrigin origin);

private:
    StoreCatalogDocument m_doc{};
    std::string m_remoteCatalogUrl;
    StoreSyncState m_syncState{StoreSyncState::LocalDemoReady};
    ErrorCode m_lastError{ErrorCode::Ok};
    std::string m_statusMessage;
    u32 m_pendingRequestId{0};
    bool m_refreshInFlight{false};
};

} // namespace nexus
