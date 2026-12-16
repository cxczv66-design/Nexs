#include "download_job.hpp"
#include "../compatibility/compat_layer.hpp"
#include "../core/nexus_error.hpp"
#include "../storage/storage_engine.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <sys/stat.h>

namespace nexus {

namespace {

constexpr std::array<u32, 64> kSha256K = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

constexpr u32 rotr32(u32 v, u32 n) noexcept {
    return (v >> n) | (v << (32u - n));
}

struct Sha256Ctx {
    u32 state[8]{
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    u64 bitCount{0};
    u8 buffer[64]{};
    std::size_t bufLen{0};

    void transform(const u8 block[64]) noexcept {
        u32 w[64]{};
        for (int i = 0; i < 16; ++i) {
            w[i] = readBe32(block + i * 4);
        }
        for (int i = 16; i < 64; ++i) {
            const u32 s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const u32 s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        u32 a = state[0], b = state[1], c = state[2], d = state[3];
        u32 e = state[4], f = state[5], g = state[6], h = state[7];
        for (int i = 0; i < 64; ++i) {
            const u32 S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
            const u32 ch = (e & f) ^ ((~e) & g);
            const u32 temp1 = h + S1 + ch + kSha256K[static_cast<std::size_t>(i)] + w[i];
            const u32 S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
            const u32 maj = (a & b) ^ (a & c) ^ (b & c);
            const u32 temp2 = S0 + maj;
            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }

    void update(const u8* data, std::size_t len) noexcept {
        for (std::size_t i = 0; i < len; ++i) {
            buffer[bufLen++] = data[i];
            if (bufLen == 64) {
                transform(buffer);
                bitCount += 512u;
                bufLen = 0;
            }
        }
    }

    void finish(u8 outHash[32]) noexcept {
        bitCount += static_cast<u64>(bufLen) * 8u;
        buffer[bufLen++] = 0x80u;
        if (bufLen > 56) {
            while (bufLen < 64) buffer[bufLen++] = 0;
            transform(buffer);
            bufLen = 0;
        }
        while (bufLen < 56) buffer[bufLen++] = 0;
        for (int i = 0; i < 8; ++i) {
            buffer[56 + i] = static_cast<u8>((bitCount >> ((7 - i) * 8)) & 0xFFu);
        }
        transform(buffer);
        for (int i = 0; i < 8; ++i) {
            outHash[i * 4 + 0] = static_cast<u8>((state[i] >> 24) & 0xFFu);
            outHash[i * 4 + 1] = static_cast<u8>((state[i] >> 16) & 0xFFu);
            outHash[i * 4 + 2] = static_cast<u8>((state[i] >> 8) & 0xFFu);
            outHash[i * 4 + 3] = static_cast<u8>(state[i] & 0xFFu);
        }
    }
};

std::string bytesToLowerHex(const u8 hash[32]) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(64, '0');
    for (int i = 0; i < 32; ++i) {
        out[static_cast<std::size_t>(i * 2)]     = kHex[(hash[i] >> 4) & 0x0Fu];
        out[static_cast<std::size_t>(i * 2 + 1)] = kHex[hash[i] & 0x0Fu];
    }
    return out;
}

bool getFileSize(const char* path, u64& outSize) noexcept {
    if (!path) return false;
    struct stat st {};
    if (::stat(path, &st) != 0 || st.st_size < 0) return false;
    outSize = static_cast<u64>(st.st_size);
    return true;
}

bool isValidSha256Hex(const std::string& hex) noexcept {
    if (hex.empty()) return true; // optional when not supplied
    if (hex.size() != 64) return false;
    for (char c : hex) {
        const bool isHex = (c >= '0' && c <= '9') ||
                           (c >= 'a' && c <= 'f') ||
                           (c >= 'A' && c <= 'F');
        if (!isHex) return false;
    }
    return true;
}

std::string sanitizeTsvField(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\t' || c == '\n' || c == '\r') {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

bool parseU64Field(const std::string& s, u64& out) noexcept {
    if (s.empty()) return false;
    char* endPtr = nullptr;
    const unsigned long long val = std::strtoull(s.c_str(), &endPtr, 10);
    if (!endPtr || *endPtr != '\0') return false;
    out = static_cast<u64>(val);
    return true;
}

std::vector<std::string> splitTabLine(const std::string& line) {
    std::vector<std::string> cols;
    std::size_t start = 0;
    while (start <= line.size()) {
        const std::size_t tab = line.find('\t', start);
        if (tab == std::string::npos) {
            cols.push_back(line.substr(start));
            break;
        }
        cols.push_back(line.substr(start, tab - start));
        start = tab + 1;
    }
    return cols;
}

bool isDisconnectError(ErrorCode code) noexcept {
    return code == ErrorCode::NetworkOffline ||
           code == ErrorCode::NetworkTimeout ||
           code == ErrorCode::DnsFailed;
}

} // namespace

std::string Sha256::digestHex(const u8* data, std::size_t length) {
    Sha256Ctx ctx;
    if (data && length > 0) {
        ctx.update(data, length);
    }
    u8 hash[32]{};
    ctx.finish(hash);
    return bytesToLowerHex(hash);
}

std::string Sha256::digestHexString(const std::string& data) {
    return digestHex(reinterpret_cast<const u8*>(data.data()), data.size());
}

bool Sha256::digestFileHex(const char* path, std::string& outHex) noexcept {
    outHex.clear();
    if (!path || !CompatibilityLayer::isPathSafeForRead(path)) {
        return false;
    }
    std::FILE* fp = std::fopen(path, "rb");
    if (!fp) return false;

    Sha256Ctx ctx;
    u8 buf[4096];
    while (true) {
        const std::size_t n = std::fread(buf, 1, sizeof(buf), fp);
        if (n > 0) {
            ctx.update(buf, n);
        }
        if (n < sizeof(buf)) {
            if (std::ferror(fp)) {
                std::fclose(fp);
                return false;
            }
            break;
        }
    }
    std::fclose(fp);

    u8 hash[32]{};
    ctx.finish(hash);
    outHex = bytesToLowerHex(hash);
    return true;
}

bool Sha256::equalsHexIgnoreCase(const std::string& a, const std::string& b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return true;
}

u8 DownloadJob::progressPercent() const noexcept {
    if (state == DownloadState::Completed) return 100;
    const u64 denom = (totalBytes > 0) ? totalBytes : expectedSizeBytes;
    if (denom == 0) return 0;
    if (downloadedBytes >= denom) return 100;
    const u64 pct = (downloadedBytes * 100u) / denom;
    return static_cast<u8>(pct > 100u ? 100u : pct);
}

const char* DownloadQueue::stateLocKey(DownloadState state) noexcept {
    switch (state) {
        case DownloadState::Queued:      return "download.state_queued";
        case DownloadState::Probing:     return "download.state_probing";
        case DownloadState::Downloading: return "download.state_downloading";
        case DownloadState::Paused:      return "download.state_paused";
        case DownloadState::Verifying:   return "download.state_verifying";
        case DownloadState::Completed:   return "download.state_completed";
        case DownloadState::Cancelled:   return "download.state_cancelled";
        case DownloadState::Failed:
        default:                         return "download.state_failed";
    }
}

Result DownloadQueue::enqueue(const std::string& title,
                              const std::string& sourceUrl,
                              const std::string& destinationPath,
                              u64 expectedSizeBytes,
                              const std::string& expectedSha256,
                              u32& outJobId,
                              ErrorLog* log,
                              const std::string& categoryTag) noexcept {
    outJobId = 0;

    ParsedUrl parsed;
    if (!NetworkEngine::parseHttpUrl(sourceUrl, parsed)) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::InvalidUrl,
                      "download", "Rejected invalid download URL.");
        }
        return Result::fail(ErrorCode::InvalidUrl);
    }

    if (destinationPath.empty() ||
        !CompatibilityLayer::isPathSafeForWrite(destinationPath.c_str(), false)) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::SecurityPathBlocked,
                      "download", "Blocked unsafe download destination path.");
        }
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }

    if (!isValidSha256Hex(expectedSha256)) {
        return Result::fail(ErrorCode::InvalidArgument);
    }

    if (m_jobs.size() >= kMaxJobs) {
        clearFinished();
        if (m_jobs.size() >= kMaxJobs) {
            return Result::fail(ErrorCode::OutOfMemory);
        }
    }

    DownloadJob job;
    job.jobId = m_nextJobId++;
    job.title = title;
    job.sourceUrl = sourceUrl;
    job.destinationPath = destinationPath;
    job.tempPath = destinationPath + ".part";
    job.expectedSha256 = expectedSha256;
    job.categoryTag = categoryTag.empty() ? std::string("PKG") : categoryTag;
    job.expectedSizeBytes = expectedSizeBytes;
    job.totalBytes = expectedSizeBytes;
    job.state = DownloadState::Queued;

    u64 existingPart = 0;
    if (getFileSize(job.tempPath.c_str(), existingPart) && existingPart > 0) {
        job.downloadedBytes = existingPart;
    }

    outJobId = job.jobId;
    m_jobs.push_back(job);
    return Result::success();
}

DownloadJob* DownloadQueue::findMutableJob(u32 jobId) noexcept {
    for (auto& j : m_jobs) {
        if (j.jobId == jobId) return &j;
    }
    return nullptr;
}

const DownloadJob* DownloadQueue::findJob(u32 jobId) const noexcept {
    for (const auto& j : m_jobs) {
        if (j.jobId == jobId) return &j;
    }
    return nullptr;
}

std::size_t DownloadQueue::activeOrQueuedCount() const noexcept {
    std::size_t count = 0;
    for (const auto& j : m_jobs) {
        if (j.state == DownloadState::Queued ||
            j.state == DownloadState::Probing ||
            j.state == DownloadState::Downloading ||
            j.state == DownloadState::Verifying) {
            ++count;
        }
    }
    return count;
}

u32 DownloadQueue::aggregateSpeedBytesPerSec() const noexcept {
    u64 total = 0;
    for (const auto& j : m_jobs) {
        if (j.state == DownloadState::Downloading || j.state == DownloadState::Probing) {
            total += j.speedBytesPerSec;
        }
    }
    return static_cast<u32>(total > 0xFFFFFFFFull ? 0xFFFFFFFFull : total);
}

void DownloadQueue::clearFinished() noexcept {
    std::vector<DownloadJob> kept;
    kept.reserve(m_jobs.size());
    for (const auto& j : m_jobs) {
        if (j.state != DownloadState::Completed && j.state != DownloadState::Cancelled) {
            kept.push_back(j);
        }
    }
    m_jobs.swap(kept);
}

Result DownloadQueue::finalizeHttpResponse(DownloadJob& job,
                                           u64 existingPartSize,
                                           const HttpResponse& resp,
                                           ErrorLog* log) noexcept {
    if (job.state == DownloadState::Paused) {
        job.speedBytesPerSec = 0;
        return Result::success();
    }

    if (job.state == DownloadState::Cancelled || resp.cancelled || resp.error == ErrorCode::NetworkCancelled) {
        std::remove(job.tempPath.c_str());
        job.downloadedBytes = 0;
        job.speedBytesPerSec = 0;
        job.state = DownloadState::Cancelled;
        job.lastError = ErrorCode::NetworkCancelled;
        job.errorDetail = "Cancelled";
        return Result::fail(ErrorCode::NetworkCancelled);
    }

    if (!resp.ok()) {
        job.speedBytesPerSec = 0;
        const ErrorCode err = resp.error != ErrorCode::Ok ? resp.error : ErrorCode::HttpError;
        if (isDisconnectError(err)) {
            job.state = DownloadState::Paused;
            job.interruptedByDisconnect = true;
            job.lastError = err;
            job.errorDetail = resp.errorDetail.empty() ? "Disconnected - waiting for HTTP 206 resume" : resp.errorDetail;
            return Result::fail(err);
        }
        job.state = DownloadState::Failed;
        job.interruptedByDisconnect = false;
        job.lastError = err;
        job.errorDetail = resp.errorDetail;
        return Result::fail(err);
    }

    job.serverSupportsRanges = resp.acceptRangesBytes;

    // Strict resume rule: append ONLY when server returned 206 + Accept-Ranges: bytes + matching start offset
    const bool hasPart = existingPartSize > 0;
    const bool validResume206 = hasPart &&
                                resp.statusCode == 206 &&
                                resp.acceptRangesBytes &&
                                resp.hasContentRange &&
                                resp.contentRangeStart == existingPartSize;

    const char* openMode = validResume206 ? "ab" : "wb";
    std::FILE* fp = std::fopen(job.tempPath.c_str(), openMode);
    if (!fp) {
        job.speedBytesPerSec = 0;
        job.state = DownloadState::Failed;
        job.lastError = ErrorCode::IoOpenFailed;
        job.errorDetail = "Unable to open staging .part file";
        return Result::fail(ErrorCode::IoOpenFailed);
    }

    if (!resp.body.empty()) {
        const std::size_t written = std::fwrite(resp.body.data(), 1, resp.body.size(), fp);
        if (written != resp.body.size()) {
            std::fclose(fp);
            job.speedBytesPerSec = 0;
            job.state = DownloadState::Failed;
            job.lastError = ErrorCode::DiskFull;
            job.errorDetail = "Write failed to .part staging file";
            return Result::fail(ErrorCode::DiskFull);
        }
    }
    std::fclose(fp);

    job.resumedFromPartial = validResume206;
    job.interruptedByDisconnect = false;
    job.speedBytesPerSec = static_cast<u32>(resp.body.size() > 0 ? resp.body.size() : 0);
    if (validResume206) {
        job.downloadedBytes = existingPartSize + resp.body.size();
        job.totalBytes = resp.contentRangeTotal > 0 ? resp.contentRangeTotal : job.downloadedBytes;
    } else {
        job.downloadedBytes = resp.body.size();
        job.totalBytes = resp.hasContentLength ? resp.contentLength : resp.body.size();
    }

    job.state = DownloadState::Verifying;

    if (job.expectedSizeBytes > 0 && job.downloadedBytes != job.expectedSizeBytes) {
        std::remove(job.tempPath.c_str());
        job.speedBytesPerSec = 0;
        job.state = DownloadState::Failed;
        job.lastError = ErrorCode::ChecksumMismatch;
        job.errorDetail = "Downloaded byte count mismatch";
        if (log) {
            log->push(ErrorSeverity::Error, ErrorCode::ChecksumMismatch,
                      "download", "Downloaded size does not match catalog metadata.");
        }
        return Result::fail(ErrorCode::ChecksumMismatch);
    }

    if (!job.expectedSha256.empty()) {
        std::string actualHex;
        if (!Sha256::digestFileHex(job.tempPath.c_str(), actualHex) ||
            !Sha256::equalsHexIgnoreCase(actualHex, job.expectedSha256)) {
            std::remove(job.tempPath.c_str());
            job.speedBytesPerSec = 0;
            job.state = DownloadState::Failed;
            job.lastError = ErrorCode::ChecksumMismatch;
            job.errorDetail = "SHA-256 verification failed";
            if (log) {
                log->push(ErrorSeverity::Error, ErrorCode::ChecksumMismatch,
                          "download", "SHA-256 checksum mismatch; staging file removed.");
            }
            return Result::fail(ErrorCode::ChecksumMismatch);
        }
    }

    std::remove(job.destinationPath.c_str());
    if (std::rename(job.tempPath.c_str(), job.destinationPath.c_str()) != 0) {
        job.speedBytesPerSec = 0;
        job.state = DownloadState::Failed;
        job.lastError = ErrorCode::IoWriteFailed;
        job.errorDetail = "Failed to finalize staging .part file";
        return Result::fail(ErrorCode::IoWriteFailed);
    }

    job.speedBytesPerSec = 0;
    job.state = DownloadState::Completed;
    job.lastError = ErrorCode::Ok;
    job.errorDetail.clear();
    return Result::success();
}

Result DownloadQueue::processJob(u32 jobId,
                                 NetworkEngine& net,
                                 ErrorLog* log) noexcept {
    DownloadJob* job = findMutableJob(jobId);
    if (!job) return Result::fail(ErrorCode::InvalidArgument);
    if (job->state == DownloadState::Cancelled) {
        return Result::fail(ErrorCode::NetworkCancelled);
    }

    if (!CompatibilityLayer::isPathSafeForWrite(job->tempPath.c_str(), false) ||
        !CompatibilityLayer::isPathSafeForWrite(job->destinationPath.c_str(), false)) {
        job->state = DownloadState::Failed;
        job->lastError = ErrorCode::SecurityPathBlocked;
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }

    job->state = DownloadState::Probing;
    job->resumedFromPartial = false;

    u64 existingPartSize = 0;
    const bool hasPart = getFileSize(job->tempPath.c_str(), existingPartSize) && existingPartSize > 0;

    HttpRequest req;
    req.url = job->sourceUrl;
    req.maxResponseBytes = NetworkEngine::kAbsoluteMaxResponseBytes;
    if (hasPart) {
        req.hasRangeStart = true;
        req.rangeStartBytes = existingPartSize;
    }

    job->state = DownloadState::Downloading;
    const HttpResponse resp = net.getBlocking(req, log);
    return finalizeHttpResponse(*job, hasPart ? existingPartSize : 0u, resp, log);
}

Result DownloadQueue::pauseJob(u32 jobId, NetworkEngine* net, ErrorLog* log) noexcept {
    DownloadJob* job = findMutableJob(jobId);
    if (!job) return Result::fail(ErrorCode::InvalidArgument);
    if (job->state == DownloadState::Completed || job->state == DownloadState::Cancelled) {
        return Result::fail(ErrorCode::InvalidArgument);
    }

    if (job->asyncInFlight && net) {
        net->cancelActiveRequest();
    }
    job->asyncInFlight = false;
    job->activeRequestId = 0;
    job->interruptedByDisconnect = false;
    job->speedBytesPerSec = 0;
    job->state = DownloadState::Paused;
    u64 partSize = 0;
    if (getFileSize(job->tempPath.c_str(), partSize)) {
        job->downloadedBytes = partSize;
    }
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok,
                  "download", "Paused download; preserved .part staging file.");
    }
    return Result::success();
}

Result DownloadQueue::resumeJob(u32 jobId, ErrorLog* log) noexcept {
    DownloadJob* job = findMutableJob(jobId);
    if (!job) return Result::fail(ErrorCode::InvalidArgument);
    if (job->state == DownloadState::Completed || job->state == DownloadState::Cancelled) {
        return Result::fail(ErrorCode::InvalidArgument);
    }

    u64 partSize = 0;
    if (getFileSize(job->tempPath.c_str(), partSize)) {
        job->downloadedBytes = partSize;
    }
    job->interruptedByDisconnect = false;
    job->lastError = ErrorCode::Ok;
    job->errorDetail.clear();
    job->state = DownloadState::Queued;
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok,
                  "download", "Resumed download job into queue.");
    }
    return Result::success();
}

Result DownloadQueue::retryJob(u32 jobId, ErrorLog* log) noexcept {
    DownloadJob* job = findMutableJob(jobId);
    if (!job) return Result::fail(ErrorCode::InvalidArgument);
    if (job->state == DownloadState::Completed) {
        return Result::fail(ErrorCode::InvalidArgument);
    }

    u64 partSize = 0;
    if (getFileSize(job->tempPath.c_str(), partSize)) {
        job->downloadedBytes = partSize;
    } else {
        job->downloadedBytes = 0;
    }
    job->interruptedByDisconnect = false;
    job->asyncInFlight = false;
    job->activeRequestId = 0;
    job->speedBytesPerSec = 0;
    job->lastError = ErrorCode::Ok;
    job->errorDetail.clear();
    job->state = DownloadState::Queued;
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok,
                  "download", "Re-queued download job for retry.");
    }
    return Result::success();
}

std::size_t DownloadQueue::autoResumeDisconnected(NetworkEngine& net, ErrorLog* log) noexcept {
    if (!net.isOnline()) return 0;
    std::size_t count = 0;
    for (auto& j : m_jobs) {
        if (j.interruptedByDisconnect &&
            (j.state == DownloadState::Paused || j.state == DownloadState::Failed)) {
            u64 partSize = 0;
            if (getFileSize(j.tempPath.c_str(), partSize)) {
                j.downloadedBytes = partSize;
            }
            j.interruptedByDisconnect = false;
            j.lastError = ErrorCode::Ok;
            j.errorDetail.clear();
            j.state = DownloadState::Queued;
            ++count;
        }
    }
    if (count > 0 && log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok,
                  "download", "Network restored; auto-resumed interrupted downloads.");
    }
    return count;
}

bool DownloadQueue::stepBackgroundDownloads(NetworkEngine& net, ErrorLog* log) noexcept {
    if (m_jobs.empty()) return false;

    net.refreshConnectionState(log);
    if (!net.isOnline()) {
        bool changed = false;
        for (auto& j : m_jobs) {
            if (j.state == DownloadState::Queued ||
                j.state == DownloadState::Probing ||
                j.state == DownloadState::Downloading) {
                j.state = DownloadState::Paused;
                j.interruptedByDisconnect = true;
                j.asyncInFlight = false;
                j.activeRequestId = 0;
                j.speedBytesPerSec = 0;
                j.lastError = ErrorCode::NetworkOffline;
                j.errorDetail = "Offline - paused for auto-resume";
                changed = true;
            }
        }
        return changed;
    }

    bool anyChange = autoResumeDisconnected(net, log) > 0;

    // 1. Poll any in-flight async transfer owned by DownloadQueue
    DownloadJob* activeJob = nullptr;
    for (auto& j : m_jobs) {
        if (j.asyncInFlight) {
            activeJob = &j;
            break;
        }
    }
    if (activeJob) {
        HttpResponse resp;
        if (!net.pollAsyncResult(resp)) {
            return anyChange;
        }
        if (resp.requestId != 0 && activeJob->activeRequestId != 0 &&
            resp.requestId != activeJob->activeRequestId) {
            return anyChange;
        }
        activeJob->asyncInFlight = false;
        activeJob->activeRequestId = 0;
        const u64 baseBytes = activeJob->resumeBaseBytes;
        activeJob->resumeBaseBytes = 0;
        finalizeHttpResponse(*activeJob, baseBytes, resp, log);
        return true;
    }

    // 2. Dispatch next queued job if NetworkEngine async slot is free
    if (net.hasPendingAsync()) {
        return anyChange;
    }
    for (auto& j : m_jobs) {
        if (j.state != DownloadState::Queued) continue;
        if (!CompatibilityLayer::isPathSafeForWrite(j.tempPath.c_str(), false) ||
            !CompatibilityLayer::isPathSafeForWrite(j.destinationPath.c_str(), false)) {
            j.state = DownloadState::Failed;
            j.lastError = ErrorCode::SecurityPathBlocked;
            j.errorDetail = "Blocked unsafe download destination";
            return true;
        }

        u64 existingPart = 0;
        const bool hasPart = getFileSize(j.tempPath.c_str(), existingPart) && existingPart > 0;
        HttpRequest req;
        req.url = j.sourceUrl;
        req.maxResponseBytes = NetworkEngine::kAbsoluteMaxResponseBytes;
        if (hasPart) {
            req.hasRangeStart = true;
            req.rangeStartBytes = existingPart;
            j.downloadedBytes = existingPart;
        }

        u32 reqId = 0;
        if (net.submitAsyncGet(req, reqId, log)) {
            j.state = DownloadState::Downloading;
            j.asyncInFlight = true;
            j.activeRequestId = reqId;
            j.resumeBaseBytes = hasPart ? existingPart : 0u;
            return true;
        }
        break;
    }

    return anyChange;
}

Result DownloadQueue::saveQueue(const StorageEngine& storage, const char* path, ErrorLog* log) const noexcept {
    if (!path || !CompatibilityLayer::isPathSafeForWrite(path, false)) {
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }

    std::ostringstream oss;
    oss << "NEXUS_DL_QUEUE_V1\n";
    for (const auto& j : m_jobs) {
        u8 persistState = static_cast<u8>(j.state);
        u8 persistInterrupted = j.interruptedByDisconnect ? 1u : 0u;
        if (j.state == DownloadState::Downloading ||
            j.state == DownloadState::Probing ||
            j.state == DownloadState::Verifying) {
            persistState = static_cast<u8>(DownloadState::Paused);
            persistInterrupted = 1u;
        }
        oss << j.jobId << '\t'
            << static_cast<unsigned>(persistState) << '\t'
            << static_cast<unsigned long long>(j.expectedSizeBytes) << '\t'
            << static_cast<unsigned long long>(j.totalBytes) << '\t'
            << static_cast<unsigned long long>(j.downloadedBytes) << '\t'
            << (j.resumedFromPartial ? 1u : 0u) << '\t'
            << static_cast<unsigned>(persistInterrupted) << '\t'
            << sanitizeTsvField(j.categoryTag) << '\t'
            << sanitizeTsvField(j.title) << '\t'
            << sanitizeTsvField(j.sourceUrl) << '\t'
            << sanitizeTsvField(j.destinationPath) << '\t'
            << sanitizeTsvField(j.expectedSha256) << '\t'
            << sanitizeTsvField(j.errorDetail) << '\n';
    }
    return storage.writeTextFileAtomic(path, oss.str(), false, log);
}

Result DownloadQueue::loadQueue(const StorageEngine& storage, const char* path, ErrorLog* log) noexcept {
    if (!path) return Result::fail(ErrorCode::InvalidArgument);
    std::string raw;
    const Result r = storage.readTextFile(path, raw, StorageEngine::kMaxConfigFileBytes * 4u, log);
    if (!r.ok()) {
        return r;
    }

    std::istringstream iss(raw);
    std::string header;
    if (!std::getline(iss, header)) {
        return Result::fail(ErrorCode::ParseError);
    }
    if (!header.empty() && header.back() == '\r') {
        header.pop_back();
    }
    if (header != "NEXUS_DL_QUEUE_V1") {
        return Result::fail(ErrorCode::ParseError);
    }

    std::vector<DownloadJob> loaded;
    u32 maxId = 0;
    std::string line;
    while (std::getline(iss, line) && loaded.size() < kMaxJobs) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const std::vector<std::string> cols = splitTabLine(line);
        if (cols.size() < 12) continue;

        u64 jid = 0, stVal = 0, expSz = 0, totSz = 0, dlSz = 0, resFlag = 0, intFlag = 0;
        if (!parseU64Field(cols[0], jid) || !parseU64Field(cols[1], stVal) ||
            !parseU64Field(cols[2], expSz) || !parseU64Field(cols[3], totSz) ||
            !parseU64Field(cols[4], dlSz) || !parseU64Field(cols[5], resFlag) ||
            !parseU64Field(cols[6], intFlag)) {
            continue;
        }
        if (stVal > static_cast<u64>(DownloadState::Failed)) continue;

        ParsedUrl parsed;
        if (!NetworkEngine::parseHttpUrl(cols[9], parsed)) continue;
        if (!CompatibilityLayer::isPathSafeForWrite(cols[10].c_str(), false)) continue;
        if (!isValidSha256Hex(cols[11])) continue;

        DownloadJob j;
        j.jobId = static_cast<u32>(jid > 0 ? jid : (maxId + 1));
        if (j.jobId > maxId) maxId = j.jobId;
        j.state = static_cast<DownloadState>(stVal);
        if (j.state == DownloadState::Downloading ||
            j.state == DownloadState::Probing ||
            j.state == DownloadState::Verifying) {
            j.state = DownloadState::Paused;
            j.interruptedByDisconnect = true;
        } else {
            j.interruptedByDisconnect = (intFlag != 0);
        }
        j.expectedSizeBytes = expSz;
        j.totalBytes = totSz;
        j.downloadedBytes = dlSz;
        j.resumedFromPartial = (resFlag != 0);
        j.categoryTag = cols[7].empty() ? std::string("PKG") : cols[7];
        j.title = cols[8];
        j.sourceUrl = cols[9];
        j.destinationPath = cols[10];
        j.tempPath = j.destinationPath + ".part";
        j.expectedSha256 = cols[11];
        if (cols.size() > 12) {
            j.errorDetail = cols[12];
        }

        u64 partBytes = 0;
        if (j.state != DownloadState::Completed && j.state != DownloadState::Cancelled &&
            getFileSize(j.tempPath.c_str(), partBytes)) {
            j.downloadedBytes = partBytes;
        }
        loaded.push_back(j);
    }

    m_jobs.swap(loaded);
    m_nextJobId = maxId + 1;
    return Result::success();
}

Result DownloadQueue::cancelAndCleanup(u32 jobId, ErrorLog* log) noexcept {
    DownloadJob* job = findMutableJob(jobId);
    if (!job) return Result::fail(ErrorCode::InvalidArgument);

    if (CompatibilityLayer::isPathSafeForWrite(job->tempPath.c_str(), false)) {
        std::remove(job->tempPath.c_str());
    }
    job->asyncInFlight = false;
    job->activeRequestId = 0;
    job->interruptedByDisconnect = false;
    job->speedBytesPerSec = 0;
    job->downloadedBytes = 0;
    job->state = DownloadState::Cancelled;
    job->lastError = ErrorCode::NetworkCancelled;
    job->errorDetail = "Cancelled by user";

    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::NetworkCancelled,
                  "download", "Download cancelled and .part file removed.");
    }
    return Result::success();
}

} // namespace nexus
