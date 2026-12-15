#include "download_job.hpp"
#include "../compatibility/compat_layer.hpp"
#include "../core/nexus_error.hpp"

#include <array>
#include <cstdio>
#include <cstring>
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
                              ErrorLog* log) noexcept {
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
    job.expectedSizeBytes = expectedSizeBytes;
    job.totalBytes = expectedSizeBytes;
    job.state = DownloadState::Queued;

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

    if (resp.cancelled || resp.error == ErrorCode::NetworkCancelled) {
        std::remove(job->tempPath.c_str());
        job->downloadedBytes = 0;
        job->state = DownloadState::Cancelled;
        job->lastError = ErrorCode::NetworkCancelled;
        job->errorDetail = "Cancelled";
        return Result::fail(ErrorCode::NetworkCancelled);
    }

    if (!resp.ok()) {
        job->state = DownloadState::Failed;
        job->lastError = resp.error != ErrorCode::Ok ? resp.error : ErrorCode::HttpError;
        job->errorDetail = resp.errorDetail;
        return Result::fail(job->lastError);
    }

    job->serverSupportsRanges = resp.acceptRangesBytes;

    // Strict resume rule: append ONLY when server returned 206 + Accept-Ranges: bytes + matching start offset
    const bool validResume206 = hasPart &&
                                resp.statusCode == 206 &&
                                resp.acceptRangesBytes &&
                                resp.hasContentRange &&
                                resp.contentRangeStart == existingPartSize;

    const char* openMode = validResume206 ? "ab" : "wb";
    std::FILE* fp = std::fopen(job->tempPath.c_str(), openMode);
    if (!fp) {
        job->state = DownloadState::Failed;
        job->lastError = ErrorCode::IoOpenFailed;
        job->errorDetail = "Unable to open staging .part file";
        return Result::fail(ErrorCode::IoOpenFailed);
    }

    if (!resp.body.empty()) {
        const std::size_t written = std::fwrite(resp.body.data(), 1, resp.body.size(), fp);
        if (written != resp.body.size()) {
            std::fclose(fp);
            job->state = DownloadState::Failed;
            job->lastError = ErrorCode::DiskFull;
            job->errorDetail = "Write failed to .part staging file";
            return Result::fail(ErrorCode::DiskFull);
        }
    }
    std::fclose(fp);

    job->resumedFromPartial = validResume206;
    if (validResume206) {
        job->downloadedBytes = existingPartSize + resp.body.size();
        job->totalBytes = resp.contentRangeTotal > 0 ? resp.contentRangeTotal : job->downloadedBytes;
    } else {
        job->downloadedBytes = resp.body.size();
        job->totalBytes = resp.hasContentLength ? resp.contentLength : resp.body.size();
    }

    job->state = DownloadState::Verifying;

    if (job->expectedSizeBytes > 0 && job->downloadedBytes != job->expectedSizeBytes) {
        std::remove(job->tempPath.c_str());
        job->state = DownloadState::Failed;
        job->lastError = ErrorCode::ChecksumMismatch;
        job->errorDetail = "Downloaded byte count mismatch";
        if (log) {
            log->push(ErrorSeverity::Error, ErrorCode::ChecksumMismatch,
                      "download", "Downloaded size does not match catalog metadata.");
        }
        return Result::fail(ErrorCode::ChecksumMismatch);
    }

    if (!job->expectedSha256.empty()) {
        std::string actualHex;
        if (!Sha256::digestFileHex(job->tempPath.c_str(), actualHex) ||
            !Sha256::equalsHexIgnoreCase(actualHex, job->expectedSha256)) {
            std::remove(job->tempPath.c_str());
            job->state = DownloadState::Failed;
            job->lastError = ErrorCode::ChecksumMismatch;
            job->errorDetail = "SHA-256 verification failed";
            if (log) {
                log->push(ErrorSeverity::Error, ErrorCode::ChecksumMismatch,
                          "download", "SHA-256 checksum mismatch; staging file removed.");
            }
            return Result::fail(ErrorCode::ChecksumMismatch);
        }
    }

    std::remove(job->destinationPath.c_str());
    if (std::rename(job->tempPath.c_str(), job->destinationPath.c_str()) != 0) {
        job->state = DownloadState::Failed;
        job->lastError = ErrorCode::IoWriteFailed;
        job->errorDetail = "Failed to finalize staging .part file";
        return Result::fail(ErrorCode::IoWriteFailed);
    }

    job->state = DownloadState::Completed;
    job->lastError = ErrorCode::Ok;
    job->errorDetail.clear();
    return Result::success();
}

Result DownloadQueue::cancelAndCleanup(u32 jobId, ErrorLog* log) noexcept {
    DownloadJob* job = findMutableJob(jobId);
    if (!job) return Result::fail(ErrorCode::InvalidArgument);

    if (CompatibilityLayer::isPathSafeForWrite(job->tempPath.c_str(), false)) {
        std::remove(job->tempPath.c_str());
    }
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
