#include "storage_engine.hpp"
#include "../compatibility/compat_layer.hpp"
#include "../core/nexus_error.hpp"

#include <cstdio>
#include <sys/stat.h>

namespace nexus {

namespace {

#if !defined(NEXUS_HOST_BUILD)
bool dirExists(const char* path) noexcept {
    if (!path || path[0] == '\0') return false;
    struct stat st {};
    if (::stat(path, &st) != 0) return false;
    return S_ISDIR(st.st_mode);
}

bool createDirIfMissing(const char* path) noexcept {
    if (!path || path[0] == '\0') return false;
    if (dirExists(path)) return true;
#if defined(_WIN32)
    return false;
#else
    return ::mkdir(path, 0775) == 0;
#endif
}
#endif

} // namespace

Result StorageEngine::init(const char* appTitleId, ErrorLog* log) noexcept {
    if (!appTitleId || appTitleId[0] == '\0') {
        if (log) {
            log->push(ErrorSeverity::Error, ErrorCode::InvalidArgument, "storage",
                      "Empty appTitleId passed to StorageEngine::init");
        }
        return Result::fail(ErrorCode::InvalidArgument);
    }

#if defined(NEXUS_HOST_BUILD)
    (void)appTitleId;
    m_usrDir = ".";
    m_initialized = true;
    return Result::success();
#else
    // Prefer standard PS3 installed USRDIR if /dev_hdd0/game/<TITLE_ID>/USRDIR exists
    const std::string gameRoot = std::string("/dev_hdd0/game/") + appTitleId;
    const std::string installedUsrDir = gameRoot + "/USRDIR";
    if (dirExists(installedUsrDir.c_str())) {
        m_usrDir = installedUsrDir;
    } else if (dirExists("/dev_hdd0")) {
        // Fallback: ensure /dev_hdd0/game/<TITLE_ID>/USRDIR or app-local dir exists safely
        createDirIfMissing("/dev_hdd0/game");
        createDirIfMissing(gameRoot.c_str());
        if (createDirIfMissing(installedUsrDir.c_str())) {
            m_usrDir = installedUsrDir;
        } else {
            m_usrDir = ".";
        }
    } else {
        m_usrDir = ".";
    }
    m_initialized = true;
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "storage",
                  "StorageEngine initialized.");
    }
    return Result::success();
#endif
}

std::string StorageEngine::resolveAppPath(const char* relativePath) const {
    if (!relativePath || relativePath[0] == '\0') {
        return m_usrDir;
    }
    if (relativePath[0] == '/') {
        return std::string(relativePath);
    }
    if (m_usrDir.empty() || m_usrDir == ".") {
        return std::string(relativePath);
    }
    return m_usrDir + "/" + relativePath;
}

bool StorageEngine::fileExists(const char* path) const noexcept {
    if (!path || path[0] == '\0') return false;
    struct stat st {};
    return ::stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

Result StorageEngine::readTextFile(const char* path, std::string& outContent,
                                   std::size_t maxBytes, ErrorLog* log) const {
    if (!CompatibilityLayer::isPathSafeForRead(path)) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::SecurityPathBlocked, "storage",
                      "Blocked unsafe read path.");
        }
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }

    std::FILE* fp = std::fopen(path, "rb");
    if (!fp) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::IoOpenFailed, "storage",
                      "Failed to open file for reading.");
        }
        return Result::fail(ErrorCode::IoOpenFailed);
    }

    if (std::fseek(fp, 0, SEEK_END) != 0) {
        std::fclose(fp);
        return Result::fail(ErrorCode::IoReadFailed);
    }
    const long fileLen = std::ftell(fp);
    if (fileLen < 0) {
        std::fclose(fp);
        return Result::fail(ErrorCode::IoReadFailed);
    }
    if (static_cast<std::size_t>(fileLen) > maxBytes) {
        std::fclose(fp);
        if (log) {
            log->push(ErrorSeverity::Error, ErrorCode::IoTooLarge, "storage",
                      "File exceeded bounded read limit.");
        }
        return Result::fail(ErrorCode::IoTooLarge);
    }
    std::rewind(fp);

    outContent.resize(static_cast<std::size_t>(fileLen));
    if (fileLen > 0) {
        const std::size_t readBytes = std::fread(&outContent[0], 1, static_cast<std::size_t>(fileLen), fp);
        if (readBytes != static_cast<std::size_t>(fileLen)) {
            std::fclose(fp);
            outContent.clear();
            return Result::fail(ErrorCode::IoReadFailed);
        }
    }
    std::fclose(fp);
    return Result::success();
}

Result StorageEngine::writeTextFileAtomic(const char* path, const std::string& content,
                                          bool allowSystemWrite, ErrorLog* log) const {
    if (!CompatibilityLayer::isPathTraversalSafe(path)) {
        if (log) {
            log->push(ErrorSeverity::Error, ErrorCode::SecurityPathBlocked, "storage",
                      "Blocked path traversal in write target.");
        }
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }
    if (CompatibilityLayer::isFlashPath(path) && !allowSystemWrite) {
        if (log) {
            log->push(ErrorSeverity::Critical, ErrorCode::SecurityFlashWriteDenied, "storage",
                      "Denied write attempt to /dev_flash without explicit authorization.");
        }
        return Result::fail(ErrorCode::SecurityFlashWriteDenied);
    }

    const std::string tmpPath = std::string(path) + ".tmp";
    std::FILE* fp = std::fopen(tmpPath.c_str(), "wb");
    if (!fp) {
        if (log) {
            log->push(ErrorSeverity::Error, ErrorCode::IoOpenFailed, "storage",
                      "Failed to open temp file for atomic write.");
        }
        return Result::fail(ErrorCode::IoOpenFailed);
    }

    if (!content.empty()) {
        const std::size_t written = std::fwrite(content.data(), 1, content.size(), fp);
        if (written != content.size()) {
            std::fclose(fp);
            std::remove(tmpPath.c_str());
            return Result::fail(ErrorCode::IoWriteFailed);
        }
    }

    if (std::fflush(fp) != 0) {
        std::fclose(fp);
        std::remove(tmpPath.c_str());
        return Result::fail(ErrorCode::IoWriteFailed);
    }
    std::fclose(fp);

    std::remove(path);
    if (std::rename(tmpPath.c_str(), path) != 0) {
        std::remove(tmpPath.c_str());
        if (log) {
            log->push(ErrorSeverity::Error, ErrorCode::IoWriteFailed, "storage",
                      "Atomic rename failed.");
        }
        return Result::fail(ErrorCode::IoWriteFailed);
    }

    return Result::success();
}

} // namespace nexus
