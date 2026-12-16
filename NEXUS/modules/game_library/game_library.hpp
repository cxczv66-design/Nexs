#pragma once

#include "../../source/core/nexus_database.hpp"
#include "../../source/core/nexus_types.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace nexus {

class ErrorLog;
class StorageEngine;

enum class GameRegion : u8 {
    All = 0,
    Usa = 1,
    Eur = 2,
    Jpn = 3,
    Asia = 4,
    Unknown = 5
};

enum class LibrarySortMode : u8 {
    Alphabetical = 0,
    Recent = 1,
    SizeDesc = 2
};

enum class LibraryFilterMode : u8 {
    All = 0,
    Favorites = 1,
    Recent = 2
};

struct LibraryGame {
    std::string titleId;
    std::string title;
    std::string titleLower;
    std::string titleIdLower;
    std::string path;
    std::string coverPath;
    std::string locationLabel;
    std::string catalogTag;
    GameSource source{GameSource::Unknown};
    GameRegion region{GameRegion::Unknown};
    u64 sizeBytes{0};
    u64 lastPlayedEpoch{0};
    u32 playCount{0};
    bool favorite{false};
    bool duplicateDetected{false};
    u32 duplicateCount{1};
};

struct ScanCandidate {
    std::string rootPath;
    std::string entryName;
    std::string fullPath;
    GameSource sourceHint{GameSource::Unknown};
    bool isIso{false};
};

struct UserGamePref {
    std::string titleId;
    bool favorite{false};
    u64 lastPlayedEpoch{0};
    u32 playCount{0};
};

struct LibraryMergeSummary {
    std::string sourceTag;
    std::size_t addedCount{0};
    std::size_t mergedCount{0};
};

class GameLibrary {
public:
    static constexpr std::size_t kMaxEntriesPerRoot = 8192u;
    static constexpr std::size_t kMaxTotalGames = 16384u;
    static constexpr std::size_t kMaxManifestJsonBytes = 4u * 1024u * 1024u;

    GameLibrary() noexcept;

    void setScanRoots(const std::vector<std::string>& roots);
    const std::vector<std::string>& scanRoots() const noexcept { return m_scanRoots; }

    // Non-blocking incremental scan (never freezes UI loop, scales to multi-drive libraries)
    void beginScan(ErrorLog* log = nullptr);
    bool stepScan(std::size_t maxEntriesPerFrame = 16, ErrorLog* log = nullptr);
    void cancelScan(ErrorLog* log = nullptr) noexcept;
    bool isScanning() const noexcept { return m_scanning; }
    std::size_t scanProcessed() const noexcept { return m_scanProcessed; }
    std::size_t scanTotal() const noexcept { return m_scanTotal; }

    // Bulk merge external JSON game libraries (items[] or games[]) with O(1) Title ID deduplication
    Result mergeManifestJson(const std::string& jsonText,
                             const std::string& sourceTag,
                             LibraryMergeSummary& outSummary,
                             ErrorLog* log = nullptr);
    Result mergeManifestFile(const StorageEngine& storage,
                             const char* path,
                             const std::string& sourceTag,
                             LibraryMergeSummary& outSummary,
                             ErrorLog* log = nullptr);
    const std::vector<LibraryMergeSummary>& mergedSources() const noexcept { return m_mergedSources; }
    void clearMergedEntries();

    const std::vector<LibraryGame>& games() const noexcept { return m_games; }
    std::size_t duplicateEntriesMerged() const noexcept { return m_duplicatesMerged; }
    u64 dataRevision() const noexcept { return m_revision; }

    // Fast O(N log N) zero-allocation query using precomputed lowercase keys
    std::vector<std::size_t> queryIndices(LibraryFilterMode filter,
                                          GameRegion regionFilter,
                                          const std::string& searchQuery,
                                          LibrarySortMode sortMode) const;

    bool toggleFavorite(const std::string& titleId);
    bool markPlayed(const std::string& titleId, u64 epochSeconds);

    // Local metadata cache + user preferences persistence (supports up to 8 MiB caches)
    Result loadCache(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr);
    Result saveCache(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr) const;
    Result loadUserPrefs(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr);
    Result saveUserPrefs(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr) const;

    static GameRegion inferRegionFromTitleId(const std::string& titleId) noexcept;
    static const char* regionName(GameRegion region) noexcept;
    static const char* sourceLocationLabel(GameSource src) noexcept;
    static std::string formatSizeHuman(u64 bytes);

private:
    void rebuildLookupMaps();
    void upsertGame(LibraryGame&& game);
    void applyUserPrefsToGames();
    bool extractTitleIdFromString(const std::string& text, std::string& outId) const;
    void ingestCandidate(const ScanCandidate& cand, ErrorLog* log);
    UserGamePref& ensurePref(const std::string& titleId);

    std::vector<std::string> m_scanRoots;
    std::vector<ScanCandidate> m_pending;
    std::vector<LibraryGame> m_games;
    std::unordered_map<std::string, std::size_t> m_indexByTitleId;
    std::unordered_map<std::string, std::size_t> m_indexByPath;
    std::vector<UserGamePref> m_prefs;
    std::vector<LibraryMergeSummary> m_mergedSources;
    bool m_scanning{false};
    std::size_t m_scanProcessed{0};
    std::size_t m_scanTotal{0};
    std::size_t m_duplicatesMerged{0};
    u64 m_revision{1};
};

} // namespace nexus
