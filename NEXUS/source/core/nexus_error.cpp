#include "nexus_error.hpp"
#include <cstring>

namespace nexus {

namespace {
void copyBounded(char* dst, std::size_t dstSize, const char* src) noexcept {
    if (!dst || dstSize == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    std::size_t i = 0;
    while (i + 1 < dstSize && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}
} // namespace

ErrorLog::ErrorLog() noexcept {
    clear();
}

void ErrorLog::clear() noexcept {
    m_head = 0;
    m_count = 0;
    m_sequence = 0;
    for (auto& rec : m_ring) {
        rec.sequence = 0;
        rec.code = ErrorCode::Ok;
        rec.severity = ErrorSeverity::Info;
        rec.module[0] = '\0';
        rec.message[0] = '\0';
    }
}

void ErrorLog::push(ErrorSeverity severity,
                    ErrorCode code,
                    const char* moduleName,
                    const char* message) noexcept {
    ErrorRecord& slot = m_ring[m_head];
    slot.sequence = ++m_sequence;
    slot.code = code;
    slot.severity = severity;
    copyBounded(slot.module, sizeof(slot.module), moduleName);
    copyBounded(slot.message, sizeof(slot.message), message);

    m_head = (m_head + 1) % kCapacity;
    if (m_count < kCapacity) {
        ++m_count;
    }
}

std::size_t ErrorLog::count() const noexcept {
    return m_count;
}

u64 ErrorLog::totalRecorded() const noexcept {
    return m_sequence;
}

bool ErrorLog::getAt(std::size_t indexFromOldest, ErrorRecord& out) const noexcept {
    if (indexFromOldest >= m_count) {
        return false;
    }
    const std::size_t oldest = (m_head + kCapacity - m_count) % kCapacity;
    const std::size_t idx = (oldest + indexFromOldest) % kCapacity;
    out = m_ring[idx];
    return true;
}

bool ErrorLog::latest(ErrorRecord& out) const noexcept {
    if (m_count == 0) {
        return false;
    }
    const std::size_t lastIdx = (m_head + kCapacity - 1) % kCapacity;
    out = m_ring[lastIdx];
    return true;
}

const char* ErrorLog::codeToString(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::Ok: return "OK";
        case ErrorCode::InvalidArgument: return "INVALID_ARGUMENT";
        case ErrorCode::NotInitialized: return "NOT_INITIALIZED";
        case ErrorCode::AlreadyInitialized: return "ALREADY_INITIALIZED";
        case ErrorCode::OutOfMemory: return "OUT_OF_MEMORY";
        case ErrorCode::IoOpenFailed: return "IO_OPEN_FAILED";
        case ErrorCode::IoReadFailed: return "IO_READ_FAILED";
        case ErrorCode::IoWriteFailed: return "IO_WRITE_FAILED";
        case ErrorCode::IoTooLarge: return "IO_TOO_LARGE";
        case ErrorCode::SecurityPathBlocked: return "SECURITY_PATH_BLOCKED";
        case ErrorCode::SecurityFlashWriteDenied: return "SECURITY_FLASH_WRITE_DENIED";
        case ErrorCode::ParseError: return "PARSE_ERROR";
        case ErrorCode::VideoInitFailed: return "VIDEO_INIT_FAILED";
        case ErrorCode::RsxInitFailed: return "RSX_INIT_FAILED";
        case ErrorCode::PadInitFailed: return "PAD_INIT_FAILED";
        case ErrorCode::NetworkInitFailed: return "NETWORK_INIT_FAILED";
        case ErrorCode::NetworkOffline: return "NETWORK_OFFLINE";
        case ErrorCode::NetworkTimeout: return "NETWORK_TIMEOUT";
        case ErrorCode::NetworkCancelled: return "NETWORK_CANCELLED";
        case ErrorCode::DnsFailed: return "DNS_FAILED";
        case ErrorCode::HttpError: return "HTTP_ERROR";
        case ErrorCode::TlsVerificationFailed: return "TLS_VERIFICATION_FAILED";
        case ErrorCode::InvalidUrl: return "INVALID_URL";
        case ErrorCode::ChecksumMismatch: return "CHECKSUM_MISMATCH";
        case ErrorCode::DiskFull: return "DISK_FULL";
        case ErrorCode::PkgInvalidHeader: return "PKG_INVALID_HEADER";
        case ErrorCode::PkgTruncated: return "PKG_TRUNCATED";
        case ErrorCode::PkgDuplicateRequest: return "PKG_DUPLICATE_REQUEST";
        case ErrorCode::InsufficientStorage: return "INSUFFICIENT_STORAGE";
        case ErrorCode::SourceUnavailable: return "SOURCE_UNAVAILABLE";
        case ErrorCode::NotImplemented: return "NOT_IMPLEMENTED";
        case ErrorCode::UnsupportedEnvironment: return "UNSUPPORTED_ENVIRONMENT";
        default: return "UNKNOWN_ERROR";
    }
}

const char* ErrorLog::severityToString(ErrorSeverity severity) noexcept {
    switch (severity) {
        case ErrorSeverity::Info: return "INFO";
        case ErrorSeverity::Warning: return "WARN";
        case ErrorSeverity::Error: return "ERROR";
        case ErrorSeverity::Critical: return "CRIT";
        default: return "UNK";
    }
}

} // namespace nexus
