#pragma once

#include "../core/nexus_types.hpp"
#include "network_engine.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;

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
    u64 expectedSizeBytes{0};
    u64 totalBytes{0};
    u64 downloadedBytes{0};
    bool serverSupportsRanges{false};
    bool resumedFromPartial{false};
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

// Bounded download foundation queue. Handles transfer staging (.part), resume verification (HTTP 206),
// cancellation + temp file cleanup, and SHA-256 / size validation. Does NOT install or execute PKGs.
class DownloadQueue {
public:
    static constexpr std::size_t kMaxJobs = 16;

    DownloadQueue() noexcept = default;

    Result enqueue(const std::string& title,
                   const std::string& sourceUrl,
                   const std::string& destinationPath,
                   u64 expectedSizeBytes,
                   const std::string& expectedSha256,
                   u32& outJobId,
                   ErrorLog* log = nullptr) noexcept;

    Result processJob(u32 jobId,
                      NetworkEngine& net,
                      ErrorLog* log = nullptr) noexcept;

    Result cancelAndCleanup(u32 jobId, ErrorLog* log = nullptr) noexcept;
    void clearFinished() noexcept;

    const DownloadJob* findJob(u32 jobId) const noexcept;
    const std::vector<DownloadJob>& jobs() const noexcept { return m_jobs; }
    std::size_t activeOrQueuedCount() const noexcept;

    static const char* stateLocKey(DownloadState state) noexcept;

private:
    DownloadJob* findMutableJob(u32 jobId) noexcept;

    std::vector<DownloadJob> m_jobs;
    u32 m_nextJobId{1};
};

} // namespace nexus
