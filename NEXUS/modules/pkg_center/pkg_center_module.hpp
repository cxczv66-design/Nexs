#pragma once

#include "../../source/compatibility/compat_layer.hpp"
#include "../../source/core/nexus_types.hpp"
#include "../../source/network/download_job.hpp"
#include "../../source/network/network_engine.hpp"
#include "../../source/storage/storage_engine.hpp"
#include "pkg_parser.hpp"

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;

enum class PkgFilterMode : u8 {
    All = 0,
    UsbOnly = 1,
    HddOnly = 2,
    ValidOnly = 3,
    IssuesOnly = 4
};

enum class PkgSortMode : u8 {
    NameAsc = 0,
    SizeDesc = 1,
    Source = 2
};

enum class PkgOperationMode : u8 {
    StageToHddPackages = 0,
    DirectInstall = 1
};

enum class PkgInstallPhase : u8 {
    Idle = 0,
    Confirming = 1,
    Validating = 2,
    Transferring = 3,
    Verifying = 4,
    Completed = 5,
    Cancelled = 6,
    Failed = 7
};

struct PkgEnvironmentAssessment {
    bool compatible{false};
    bool fat32SizeWarning{false};
    FeatureAvailability stagingAvailability{FeatureAvailability::Unknown};
    FeatureAvailability directInstallAvailability{FeatureAvailability::Unsupported};
    std::string summary;
    std::string guidance;
};

struct PkgInstallHistoryEntry {
    u64 timestampEpoch{0};
    std::string fileName;
    std::string titleId;
    std::string contentId;
    std::string sourceLabel;
    std::string destinationPath;
    PkgOperationMode operation{PkgOperationMode::StageToHddPackages};
    PkgInstallPhase outcome{PkgInstallPhase::Failed};
    ErrorCode errorCode{ErrorCode::Ok};
    std::string detail;
};

struct PkgOperationStatus {
    PkgInstallPhase phase{PkgInstallPhase::Idle};
    PkgOperationMode mode{PkgOperationMode::StageToHddPackages};
    std::string fileName;
    std::string titleId;
    std::string contentId;
    std::string sourcePath;
    std::string sourceLabel;
    std::string destinationPath;
    std::string expectedSha256;
    std::string computedSha256;
    u64 bytesProcessed{0};
    u64 totalBytes{0};
    ErrorCode lastError{ErrorCode::Ok};
    std::string statusMessage;

    u8 progressPercent() const noexcept;
    bool isBusy() const noexcept {
        return phase == PkgInstallPhase::Confirming ||
               phase == PkgInstallPhase::Validating ||
               phase == PkgInstallPhase::Transferring ||
               phase == PkgInstallPhase::Verifying;
    }
};

// Abstract backend for direct in-app PS3 PKG installation.
// On real PS3 PSL1GHT userland, no documented safe silent install API exists without
// VSH XMB IPC or unverified syscalls, so Ps3UserlandPkgBackend reports unsupported honestly.
class IPkgInstallerBackend {
public:
    virtual ~IPkgInstallerBackend() noexcept = default;
    virtual bool supportsDirectInstall() const noexcept = 0;
    virtual const char* backendName() const noexcept = 0;
    virtual Result beginInstall(const PkgInfo& pkg, ErrorLog* log) noexcept = 0;
    virtual Result stepInstall(u8& outPercent, bool& outFinished,
                               std::string& outDetail, ErrorLog* log) noexcept = 0;
    virtual void cancelInstall(ErrorLog* log) noexcept = 0;
};

class Ps3UserlandPkgBackend final : public IPkgInstallerBackend {
public:
    bool supportsDirectInstall() const noexcept override { return false; }
    const char* backendName() const noexcept override {
        return "PS3 Userland (No Direct Install API)";
    }
    Result beginInstall(const PkgInfo& pkg, ErrorLog* log) noexcept override;
    Result stepInstall(u8& outPercent, bool& outFinished,
                       std::string& outDetail, ErrorLog* log) noexcept override;
    void cancelInstall(ErrorLog* log) noexcept override;
};

// Free-space probe interface (testable with custom storage capacity in unit tests).
class IStorageSpaceProbe {
public:
    virtual ~IStorageSpaceProbe() noexcept = default;
    virtual bool queryFreeBytes(const char* path, u64& outFreeBytes) const noexcept = 0;
};

class SystemStorageSpaceProbe final : public IStorageSpaceProbe {
public:
    bool queryFreeBytes(const char* path, u64& outFreeBytes) const noexcept override;
};

class PkgCenterModule {
public:
    static constexpr std::size_t kMaxPackages = 256u;
    static constexpr std::size_t kMaxHistoryEntries = 64u;
    static constexpr std::size_t kStageChunkBytes = 64u * 1024u;
    static constexpr std::size_t kChunksPerStep = 8u;
    static constexpr u64 kSafetyMarginBytes = 1024ull * 1024ull; // 1 MiB headroom

    PkgCenterModule() noexcept = default;
    ~PkgCenterModule() noexcept;

    PkgCenterModule(const PkgCenterModule&) = delete;
    PkgCenterModule& operator=(const PkgCenterModule&) = delete;

    void configure(const StorageEngine& storage,
                   IPkgInstallerBackend* customBackend = nullptr,
                   IStorageSpaceProbe* customSpaceProbe = nullptr) noexcept;

    void setScanRoots(const std::vector<std::pair<std::string, std::string>>& rootsWithLabels);
    void resetDefaultPs3ScanRoots(const StorageEngine& storage);
    void setStagingDirectory(const std::string& dirPath);
    const std::string& stagingDirectory() const noexcept { return m_stagingDir; }

    // Non-blocking scan + blocking convenience wrapper
    void beginScan(ErrorLog* log = nullptr);
    bool stepScan(std::size_t maxPerFrame = 4, ErrorLog* log = nullptr);
    void refreshPackages(ErrorLog* log = nullptr);
    bool isScanning() const noexcept { return m_scanning; }
    std::size_t scanProcessed() const noexcept { return m_scanProcessed; }
    std::size_t scanTotal() const noexcept { return m_scanTotal; }

    const std::vector<PkgInfo>& packages() const noexcept { return m_packages; }
    std::vector<std::size_t> queryIndices(PkgFilterMode filter,
                                          PkgSortMode sortMode,
                                          const std::string& searchQuery) const;

    Result inspectPackage(std::size_t rawIndex,
                          bool computeSha256,
                          const std::string& expectedSha256Hex,
                          ErrorLog* log = nullptr) noexcept;

    static PkgEnvironmentAssessment validateForEnvironment(const PkgInfo& pkg,
                                                          const CompatibilityLayer& compat);

    // Explicit two-step user confirmation flow
    Result requestOperation(std::size_t rawIndex,
                            PkgOperationMode mode,
                            const std::string& expectedSha256Hex,
                            const CompatibilityLayer& compat,
                            u64 nowEpochSeconds,
                            ErrorLog* log = nullptr) noexcept;

    Result confirmAndStart(const StorageEngine& storage, ErrorLog* log = nullptr) noexcept;
    bool stepOperation(const StorageEngine& storage, ErrorLog* log = nullptr) noexcept;
    void cancelOperation(const StorageEngine& storage, ErrorLog* log = nullptr) noexcept;
    void dismissCompletedStatus() noexcept;

    // Authorized Store/DownloadQueue handoff: stages .pkg into downloads/ or HDD0 packages
    // with SHA-256 verification and NEVER auto-installs upon completion.
    Result enqueueAuthorizedPkgDownload(const std::string& title,
                                        const std::string& sourceUrl,
                                        const std::string& fileName,
                                        u64 expectedSizeBytes,
                                        const std::string& expectedSha256Hex,
                                        DownloadQueue& queue,
                                        const StorageEngine& storage,
                                        u32& outJobId,
                                        ErrorLog* log = nullptr) noexcept;

    const PkgOperationStatus& operationStatus() const noexcept { return m_op; }
    const std::vector<PkgInstallHistoryEntry>& history() const noexcept { return m_history; }

    Result loadHistory(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr);
    Result saveHistory(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr) const;

    static const char* filterLocKey(PkgFilterMode f) noexcept;
    static const char* sortLocKey(PkgSortMode s) noexcept;
    static const char* phaseLocKey(PkgInstallPhase p) noexcept;
    static const char* modeLocKey(PkgOperationMode m) noexcept;
    static std::string sanitizePkgFileName(const std::string& name);

private:
    void closeStageHandles(bool removePartFile) noexcept;
    void recordHistory(const StorageEngine& storage,
                       PkgInstallPhase outcome,
                       ErrorCode err,
                       const std::string& detail,
                       ErrorLog* log) noexcept;

    struct ScanCandidate {
        std::string filePath;
        std::string sourceLabel;
    };

    std::vector<std::pair<std::string, std::string>> m_scanRoots;
    std::vector<ScanCandidate> m_pendingScan;
    std::vector<PkgInfo> m_packages;
    std::vector<PkgInstallHistoryEntry> m_history;

    std::string m_stagingDir{"/dev_hdd0/packages"};
    std::string m_historyRelPath{"config/pkg_history.tsv"};
    bool m_scanning{false};
    std::size_t m_scanProcessed{0};
    std::size_t m_scanTotal{0};

    Ps3UserlandPkgBackend m_defaultBackend;
    IPkgInstallerBackend* m_backend{&m_defaultBackend};
    SystemStorageSpaceProbe m_defaultSpaceProbe;
    IStorageSpaceProbe* m_spaceProbe{&m_defaultSpaceProbe};

    PkgOperationStatus m_op{};
    std::string m_partPath;
    std::FILE* m_srcFp{nullptr};
    std::FILE* m_dstFp{nullptr};
    u64 m_pendingTimestamp{0};
};

} // namespace nexus
