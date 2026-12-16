#pragma once

#include "../core/nexus_types.hpp"
#include <string>

namespace nexus {

class ErrorLog;

class StorageEngine {
public:
    static constexpr std::size_t kMaxConfigFileBytes = 256u * 1024u; // 256 KiB cap
    static constexpr std::size_t kMaxLibraryCacheBytes = 8u * 1024u * 1024u; // 8 MiB cap for huge libraries

    StorageEngine() noexcept = default;

    Result init(const char* appTitleId, ErrorLog* log = nullptr) noexcept;

    const std::string& usrDir() const noexcept { return m_usrDir; }
    std::string resolveAppPath(const char* relativePath) const;

    bool fileExists(const char* path) const noexcept;
    Result readTextFile(const char* path, std::string& outContent,
                        std::size_t maxBytes = kMaxConfigFileBytes,
                        ErrorLog* log = nullptr) const;
    Result writeTextFileAtomic(const char* path, const std::string& content,
                               bool allowSystemWrite = false,
                               ErrorLog* log = nullptr) const;

private:
    std::string m_usrDir;
    bool m_initialized{false};
};

} // namespace nexus
