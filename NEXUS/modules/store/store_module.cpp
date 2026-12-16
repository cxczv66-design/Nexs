#include "store_module.hpp"
#include "../../source/compatibility/compat_layer.hpp"
#include "../../source/core/nexus_error.hpp"

#include <cctype>

namespace nexus {

namespace {

inline char lowerAsciiChar(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string toLowerAscii(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        ch = lowerAsciiChar(ch);
    }
    return out;
}

bool containsCaseInsensitive(const std::string& haystack, const std::string& needleLower) noexcept {
    if (needleLower.empty()) return true;
    if (haystack.size() < needleLower.size()) return false;
    const std::size_t limit = haystack.size() - needleLower.size();
    for (std::size_t i = 0; i <= limit; ++i) {
        std::size_t j = 0;
        while (j < needleLower.size() && lowerAsciiChar(haystack[i + j]) == needleLower[j]) {
            ++j;
        }
        if (j == needleLower.size()) return true;
    }
    return false;
}

bool matchesCategory(const StoreCatalogItem& item, StoreCategoryFilter cat) {
    if (cat == StoreCategoryFilter::All) return true;
    const std::string low = toLowerAscii(item.category);
    switch (cat) {
        case StoreCategoryFilter::Homebrew:
            return item.contentType == StoreContentType::HomebrewApp || low == "homebrew";
        case StoreCategoryFilter::Utilities:
            return item.contentType == StoreContentType::Utility || low == "utilities" || low == "utility";
        case StoreCategoryFilter::Themes:
            return item.contentType == StoreContentType::ThemePack || low == "themes" || low == "theme";
        case StoreCategoryFilter::Demonstration:
            return item.contentType == StoreContentType::DemoPackage || low == "demonstration" || low == "demo";
        case StoreCategoryFilter::All:
        default:
            return true;
    }
}

std::string sanitizeFileToken(const std::string& id) {
    std::string out;
    out.reserve(id.size());
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') ||
                        (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') ||
                        c == '_' || c == '-';
        out.push_back(ok ? c : '_');
    }
    if (out.empty()) out = "package";
    return out;
}

} // namespace

void StoreModule::rebuildIdMap() {
    m_indexById.clear();
    m_indexById.reserve(m_doc.items.size());
    for (std::size_t i = 0; i < m_doc.items.size(); ++i) {
        if (!m_doc.items[i].id.empty()) {
            m_indexById[toLowerAscii(m_doc.items[i].id)] = i;
        }
    }
}

Result StoreModule::loadLocalDemo(const StorageEngine& storage, ErrorLog* log) noexcept {
    LocalDemoCatalogProvider provider(storage, "assets/catalog/demo_store.json");
    const Result res = provider.loadCatalog(m_doc, log);
    m_mergedSources.clear();
    rebuildIdMap();
    ++m_revision;
    m_syncState = StoreSyncState::LocalDemoReady;
    m_lastError = res.code;
    m_statusMessage = "Loaded local [DEMO] metadata catalog";
    return res;
}

Result StoreModule::loadFromJson(const std::string& jsonText,
                                 CatalogOrigin defaultOrigin,
                                 ErrorLog* log) noexcept {
    StoreCatalogDocument parsed;
    const Result res = CatalogJsonParser::parseStoreCatalog(jsonText, defaultOrigin, parsed, log);
    if (!res.ok()) {
        m_lastError = res.code;
        return res;
    }
    m_doc = parsed;
    m_mergedSources.clear();
    rebuildIdMap();
    ++m_revision;
    m_syncState = (defaultOrigin == CatalogOrigin::RemoteAuthorized)
                      ? StoreSyncState::RemoteReady
                      : StoreSyncState::LocalDemoReady;
    m_lastError = ErrorCode::Ok;
    return Result::success();
}

Result StoreModule::mergeCatalogDocument(const StoreCatalogDocument& doc,
                                         CatalogSourceSummary& outSummary,
                                         ErrorLog* log) noexcept {
    outSummary = CatalogSourceSummary{};
    outSummary.sourceName = !doc.sourceLabel.empty()
                                ? doc.sourceLabel
                                : (!doc.catalogName.empty() ? doc.catalogName : std::string("External Catalog"));

    if (m_indexById.empty() && !m_doc.items.empty()) {
        rebuildIdMap();
    }

    for (const StoreCatalogItem& item : doc.items) {
        if (item.id.empty() || item.title.empty()) continue;
        const std::string key = toLowerAscii(item.id);
        const auto it = m_indexById.find(key);
        if (it != m_indexById.end() && it->second < m_doc.items.size()) {
            m_doc.items[it->second] = item;
            ++outSummary.updatedCount;
        } else if (m_doc.items.size() < CatalogJsonParser::kMaxCatalogItems) {
            const std::size_t newIdx = m_doc.items.size();
            m_doc.items.push_back(item);
            m_indexById.emplace(key, newIdx);
            ++outSummary.addedCount;
        }
    }

    m_mergedSources.push_back(outSummary);
    ++m_revision;
    if (doc.origin == CatalogOrigin::RemoteAuthorized) {
        m_syncState = StoreSyncState::RemoteReady;
    }
    m_lastError = ErrorCode::Ok;
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "store",
                  "Merged additional store catalog source.");
    }
    return Result::success();
}

Result StoreModule::mergeFromJson(const std::string& jsonText,
                                  CatalogOrigin defaultOrigin,
                                  const std::string& sourceLabelOverride,
                                  CatalogSourceSummary& outSummary,
                                  ErrorLog* log) noexcept {
    outSummary = CatalogSourceSummary{};
    StoreCatalogDocument parsed;
    const Result res = CatalogJsonParser::parseStoreCatalog(jsonText, defaultOrigin, parsed, log);
    if (!res.ok()) {
        m_lastError = res.code;
        return res;
    }
    if (!sourceLabelOverride.empty()) {
        parsed.sourceLabel = sourceLabelOverride;
    }
    return mergeCatalogDocument(parsed, outSummary, log);
}

Result StoreModule::mergeLocalCatalogFile(const StorageEngine& storage,
                                          const char* path,
                                          const std::string& sourceLabelOverride,
                                          CatalogSourceSummary& outSummary,
                                          ErrorLog* log) noexcept {
    outSummary = CatalogSourceSummary{};
    std::string raw;
    const Result readRes = storage.readTextFile(
        path, raw, CatalogJsonParser::kMaxCatalogJsonBytes, log);
    if (!readRes.ok()) {
        m_lastError = readRes.code;
        return readRes;
    }
    return mergeFromJson(raw, CatalogOrigin::LocalDemonstration, sourceLabelOverride, outSummary, log);
}

Result StoreModule::beginRemoteRefresh(NetworkEngine& net, ErrorLog* log) noexcept {
    if (m_refreshInFlight) {
        return Result::fail(ErrorCode::AlreadyInitialized);
    }

    if (m_remoteCatalogUrl.empty()) {
        m_syncState = net.isOnline() ? StoreSyncState::LocalDemoReady : StoreSyncState::OfflineFallback;
        m_lastError = ErrorCode::InvalidUrl;
        m_statusMessage = "No authorized remote catalog URL configured; showing [DEMO] entries.";
        return Result::fail(ErrorCode::InvalidUrl);
    }

    net.refreshConnectionState(log);
    if (!net.isOnline()) {
        m_syncState = StoreSyncState::OfflineFallback;
        m_lastError = ErrorCode::NetworkOffline;
        m_statusMessage = "Network offline; displaying local [DEMO] catalog.";
        return Result::fail(ErrorCode::NetworkOffline);
    }

    HttpRequest req;
    req.url = m_remoteCatalogUrl;
    req.maxResponseBytes = CatalogJsonParser::kMaxCatalogJsonBytes;

    u32 reqId = 0;
    if (!net.submitAsyncGet(req, reqId, log)) {
        m_syncState = StoreSyncState::ErrorFallback;
        m_lastError = ErrorCode::InvalidUrl;
        m_statusMessage = "Unable to queue remote catalog request.";
        return Result::fail(ErrorCode::InvalidUrl);
    }

    m_pendingRequestId = reqId;
    m_refreshInFlight = true;
    m_syncState = StoreSyncState::FetchingRemote;
    m_lastError = ErrorCode::Ok;
    m_statusMessage = "Fetching remote catalog metadata...";
    return Result::success();
}

bool StoreModule::pollRemoteRefresh(NetworkEngine& net, ErrorLog* log) noexcept {
    if (!m_refreshInFlight) return false;

    HttpResponse resp;
    if (!net.pollAsyncResult(resp)) {
        return false;
    }
    if (resp.requestId != 0 && resp.requestId != m_pendingRequestId) {
        return false;
    }

    m_refreshInFlight = false;
    m_pendingRequestId = 0;

    if (!resp.ok()) {
        m_lastError = resp.error != ErrorCode::Ok ? resp.error : ErrorCode::HttpError;
        m_syncState = (m_lastError == ErrorCode::NetworkOffline)
                          ? StoreSyncState::OfflineFallback
                          : StoreSyncState::ErrorFallback;
        m_statusMessage = resp.errorDetail.empty() ? "Remote catalog fetch failed" : resp.errorDetail;
        if (log) {
            log->push(ErrorSeverity::Warning, m_lastError, "store", m_statusMessage.c_str());
        }
        return true;
    }

    StoreCatalogDocument remoteDoc;
    const Result parseRes = CatalogJsonParser::parseStoreCatalog(
        resp.body, CatalogOrigin::RemoteAuthorized, remoteDoc, log);
    if (!parseRes.ok()) {
        m_lastError = parseRes.code;
        m_syncState = StoreSyncState::ErrorFallback;
        m_statusMessage = "Remote catalog JSON rejected (invalid or oversized).";
        return true;
    }

    m_doc = remoteDoc;
    m_mergedSources.clear();
    rebuildIdMap();
    ++m_revision;
    m_lastError = ErrorCode::Ok;
    m_syncState = StoreSyncState::RemoteReady;
    m_statusMessage = "Remote catalog synchronized.";
    return true;
}

std::vector<std::size_t> StoreModule::queryIndices(StoreCategoryFilter category,
                                                   const std::string& searchQuery) const {
    const std::string qLower = toLowerAscii(searchQuery);
    std::vector<std::size_t> out;
    out.reserve(m_doc.items.size());
    for (std::size_t i = 0; i < m_doc.items.size(); ++i) {
        const StoreCatalogItem& item = m_doc.items[i];
        if (!matchesCategory(item, category)) continue;
        if (!qLower.empty() &&
            !containsCaseInsensitive(item.title, qLower) &&
            !containsCaseInsensitive(item.subtitle, qLower) &&
            !containsCaseInsensitive(item.category, qLower) &&
            !containsCaseInsensitive(item.sourceAttribution, qLower)) {
            continue;
        }
        out.push_back(i);
    }
    return out;
}

std::size_t StoreModule::featuredItemIndex() const noexcept {
    for (std::size_t i = 0; i < m_doc.items.size(); ++i) {
        if (m_doc.items[i].featured) return i;
    }
    return 0;
}

Result StoreModule::queueDownloadForItem(std::size_t itemIndex,
                                         DownloadQueue& queue,
                                         NetworkEngine& net,
                                         const StorageEngine& storage,
                                         u32& outJobId,
                                         ErrorLog* log) noexcept {
    outJobId = 0;
    if (itemIndex >= m_doc.items.size()) {
        return Result::fail(ErrorCode::InvalidArgument);
    }
    const StoreCatalogItem& item = m_doc.items[itemIndex];
    if (item.isDemoEntry() || item.packageUrl.empty()) {
        m_statusMessage = "Local [DEMO] metadata entry has no remote download package.";
        return Result::fail(ErrorCode::NotImplemented);
    }
    if (!net.isOnline()) {
        m_statusMessage = "Cannot queue download while network is offline.";
        return Result::fail(ErrorCode::NetworkOffline);
    }

    const std::string destPath = storage.resolveAppPath(
        ("downloads/" + sanitizeFileToken(item.id) + ".bin").c_str());
    if (!CompatibilityLayer::isPathSafeForWrite(destPath.c_str(), false)) {
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }

    const Result res = queue.enqueue(item.title, item.packageUrl, destPath,
                                     item.sizeBytes, item.sha256, outJobId, log, item.category);
    if (res.ok()) {
        m_statusMessage = "Queued verified download job.";
    }
    return res;
}

const char* StoreModule::categoryFilterLocKey(StoreCategoryFilter f) noexcept {
    switch (f) {
        case StoreCategoryFilter::Homebrew:      return "store.cat_homebrew";
        case StoreCategoryFilter::Utilities:     return "store.cat_utilities";
        case StoreCategoryFilter::Themes:        return "store.cat_themes";
        case StoreCategoryFilter::Demonstration: return "store.cat_demo";
        case StoreCategoryFilter::All:
        default:                                 return "store.cat_all";
    }
}

const char* StoreModule::availabilityLocKey(AvailabilityState s) noexcept {
    switch (s) {
        case AvailabilityState::RemoteAvailable:    return "store.avail_remote";
        case AvailabilityState::OfflineUnavailable: return "store.avail_offline";
        case AvailabilityState::Unsupported:        return "store.avail_unsupported";
        case AvailabilityState::LocalDemoOnly:
        default:                                    return "store.avail_demo";
    }
}

const char* StoreModule::installReqLocKey(InstallRequirement req) noexcept {
    switch (req) {
        case InstallRequirement::ManualPkgViaPkgCenter: return "store.req_manual_pkg";
        case InstallRequirement::ArchiveExtractToHdd0:  return "store.req_archive";
        case InstallRequirement::InternalThemeApply:    return "store.req_theme";
        case InstallRequirement::LocalDemoMetadataOnly:
        default:                                        return "store.req_demo_only";
    }
}

const char* StoreModule::contentTypeLocKey(StoreContentType t) noexcept {
    switch (t) {
        case StoreContentType::Utility:     return "store.type_utility";
        case StoreContentType::ThemePack:   return "store.type_theme";
        case StoreContentType::DemoPackage: return "store.type_demo";
        case StoreContentType::HomebrewApp:
        default:                            return "store.type_homebrew";
    }
}

const char* StoreModule::syncStateLocKey(StoreSyncState s) noexcept {
    switch (s) {
        case StoreSyncState::FetchingRemote:  return "store.sync_loading";
        case StoreSyncState::RemoteReady:     return "store.sync_remote";
        case StoreSyncState::OfflineFallback: return "store.sync_offline";
        case StoreSyncState::ErrorFallback:   return "store.sync_error";
        case StoreSyncState::LocalDemoReady:
        default:                              return "store.sync_demo";
    }
}

std::string StoreModule::originBadgeText(CatalogOrigin origin) {
    return (origin == CatalogOrigin::RemoteAuthorized) ? "[REMOTE]" : "[DEMO]";
}

} // namespace nexus
