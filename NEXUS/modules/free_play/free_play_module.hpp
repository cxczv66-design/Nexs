#pragma once

#include "../../source/core/nexus_types.hpp"
#include "../../source/storage/storage_engine.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;

enum class FreePlayCategory : u8 {
    NativeHomebrew = 0,
    VerifiedFreeToPlay = 1,
    PublicDomain = 2,
    OpenSource = 3,
    BrowserBased = 4,
    StreamingService = 5,
    Count = 6
};

enum class FreePlayCategoryFilter : u8 {
    All = 0,
    NativeHomebrew = 1,
    VerifiedFreeToPlay = 2,
    PublicDomain = 3,
    OpenSource = 4,
    BrowserBased = 5,
    StreamingService = 6
};

enum class ExecutionMethod : u8 {
    NativePs3Executable = 0,
    RequiresInstallation = 1,
    RequiresDisc = 2,
    RequiresExternalService = 3,
    CatalogEntryOnly = 4,
    NotCurrentlySupported = 5
};

struct FreePlayEntry {
    std::string id;
    std::string title;
    std::string subtitle;
    FreePlayCategory category{FreePlayCategory::NativeHomebrew};
    ExecutionMethod executionMethod{ExecutionMethod::CatalogEntryOnly};
    std::string license;
    std::string origin{"local_demo"};
    std::string compatibility;
    std::string artworkPath;
    std::string executablePath;
    std::string supportNotice;
    std::string description;
    bool executableVerified{false};

    bool isLaunchable() const noexcept {
        return executionMethod == ExecutionMethod::NativePs3Executable &&
               executableVerified &&
               !executablePath.empty();
    }
};

class FreePlayModule {
public:
    static constexpr std::size_t kMaxEntries = 2048u;
    static constexpr std::size_t kMaxJsonBytes = 2u * 1024u * 1024u;

    FreePlayModule() noexcept = default;

    Result loadLocalCatalog(const StorageEngine& storage, ErrorLog* log = nullptr) noexcept;
    Result loadFromJson(const std::string& jsonText, ErrorLog* log = nullptr) noexcept;
    void buildBuiltInCatalog();

    const std::vector<FreePlayEntry>& entries() const noexcept { return m_entries; }
    std::vector<std::size_t> queryIndices(FreePlayCategoryFilter filter,
                                          const std::string& searchQuery) const;

    static const char* categoryLocKey(FreePlayCategory cat) noexcept;
    static const char* filterLocKey(FreePlayCategoryFilter filter) noexcept;
    static const char* executionMethodLocKey(ExecutionMethod method) noexcept;
    static const char* actionLabelLocKey(const FreePlayEntry& entry) noexcept;

private:
    std::vector<FreePlayEntry> m_entries;
};

} // namespace nexus
