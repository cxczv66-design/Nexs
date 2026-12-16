#pragma once

#include "../core/nexus_types.hpp"
#include "network_engine.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;
class StorageEngine;

enum class DownloadState : u8 {
    Queued = 0,
    Probing = 1,
    Downloading = 2,
    Paused = 3,
    Verifying = 4,
    Completed = 5,
    Cancelled = 6,
    Failed = 7
};

struct DownloadJob {
    u32 jobId{0};
    std::string title;
    std::string sourceUrl;
    std::string destinationPath;
    std::string tempPath;
    std::string expectedSha256;
    std::string categoryTag{"PKG"};
    u64 expectedSizeBytes{0};
    u64 totalBytes{0};
    u64 downloadedBytes{0};
    u64 resumeBaseBytes{0};
    u32 speedBytesPerSec{0};
    u32 activeRequestId{0};
    bool serverSupportsRanges{false};
    bool resumedFromPartial{false};
    bool interruptedByDisconnect{false};
    bool asyncInFlight{false};
    DownloadState state{DownloadState::Queued};
    ErrorCode lastError{ErrorCode::Ok};
    std::string errorDetail;

    u8 progressPercent() const noexcept;
};

class Sha256 {
public:
    static std::string digestHex(const u8* data, std::size_t length);
    static std::string digestHexString(const std::string& data);
    static bool digestFileHex(const char* path, std::string& outHex) noexcept;
    static bool equalsHexIgnoreCase(const std::string& a, const std::string& b) noexcept;
};

// Bounded download queue. Handles non-blocking background transfers, .part staging,
// HTTP 206 Range resume on reconnect/restart, SHA-256 verification, and persistent queue state.
class DownloadQueue {
public:
    static constexpr std::size_t kMaxJobs = 64;

    DownloadQueue() noexcept = default;

    Result enqueue(const std::string& title,
                   const std::string& sourceUrl,
                   const std::string& destinationPath,
                   u64 expectedSizeBytes,
                   const std::string& expectedSha256,
                   u32& outJobId,
                   ErrorLog* log = nullptr,
                   const std::string& categoryTag = "PKG") noexcept;

    Result processJob(u32 jobId,
                      NetworkEngine& net,
                      ErrorLog* log = nullptr) noexcept;

    Result pauseJob(u32 jobId, NetworkEngine* net = nullptr, ErrorLog* log = nullptr) noexcept;
    Result resumeJob(u32 jobId, ErrorLog* log = nullptr) noexcept;
    Result retryJob(u32 jobId, ErrorLog* log = nullptr) noexcept;
    std::size_t autoResumeDisconnected(NetworkEngine& net, ErrorLog* log = nullptr) noexcept;
    bool stepBackgroundDownloads(NetworkEngine& net, ErrorLog* log = nullptr) noexcept;

    Result saveQueue(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr) const noexcept;
    Result loadQueue(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr) noexcept;

    Result cancelAndCleanup(u32 jobId, ErrorLog* log = nullptr) noexcept;
    void clearFinished() noexcept;

    const DownloadJob* findJob(u32 jobId) const noexcept;
    const std::vector<DownloadJob>& jobs() const noexcept { return m_jobs; }
    std::size_t activeOrQueuedCount() const noexcept;
    u32 aggregateSpeedBytesPerSec() const noexcept;

    static const char* stateLocKey(DownloadState state) noexcept;

private:
    DownloadJob* findMutableJob(u32 jobId) noexcept;
    Result finalizeHttpResponse(DownloadJob& job,
                                u64 existingPartSize,
                                const HttpResponse& resp,
                                ErrorLog* log) noexcept;

    std::vector<DownloadJob> m_jobs;
    u32 m_nextJobId{1};
};

} // namespace nexus
