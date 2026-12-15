#pragma once

#include "nexus_types.hpp"
#include <string>

namespace nexus {

class StorageEngine;
class ErrorLog;

enum class LanguageCode : u8 {
    English = 0,
    Arabic = 1
};

enum class PreferredVideoMode : u8 {
    Auto = 0,
    Mode1080p = 1,
    Mode720p = 2
};

struct NexusConfig {
    LanguageCode language{LanguageCode::English};
    PreferredVideoMode videoMode{PreferredVideoMode::Auto};
    u8 analogDeadzone{28};     // 0..100 on a 0..127 axis range
    u8 overscanPercent{3};     // 0..10% safe area margin
    bool showDiagnostics{true};
    bool safeMode{true};
};

class ConfigManager {
public:
    ConfigManager() noexcept = default;

    const NexusConfig& data() const noexcept { return m_config; }
    NexusConfig& mutableData() noexcept { return m_config; }

    Result load(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr);
    Result save(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr) const;

    bool parseFromString(const std::string& text) noexcept;
    std::string serializeToString() const;

    static u8 clampDeadzone(i32 value) noexcept;
    static u8 clampOverscan(i32 value) noexcept;

private:
    NexusConfig m_config{};
};

} // namespace nexus
