#include "nexus_config.hpp"
#include "nexus_error.hpp"
#include "../storage/storage_engine.hpp"

#include <cstdlib>
#include <sstream>

namespace nexus {

namespace {

std::string trim(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return s.substr(start, end - start);
}

bool parseStrictInt(const std::string& val, i32& out) noexcept {
    if (val.empty()) return false;
    char* endPtr = nullptr;
    const long parsed = std::strtol(val.c_str(), &endPtr, 10);
    if (!endPtr || *endPtr != '\0') return false;
    if (parsed < -1000000L || parsed > 1000000L) return false;
    out = static_cast<i32>(parsed);
    return true;
}

} // namespace

u8 ConfigManager::clampDeadzone(i32 value) noexcept {
    if (value < 8) return 8;
    if (value > 96) return 96;
    return static_cast<u8>(value);
}

u8 ConfigManager::clampOverscan(i32 value) noexcept {
    if (value < 0) return 0;
    if (value > 10) return 10;
    return static_cast<u8>(value);
}

bool ConfigManager::parseFromString(const std::string& text) noexcept {
    NexusConfig parsed{};
    std::size_t validPairs = 0;

    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') {
            continue;
        }
        const std::size_t eq = cleaned.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = trim(cleaned.substr(0, eq));
        const std::string val = trim(cleaned.substr(eq + 1));

        if (key == "language") {
            if (val == "ar") { parsed.language = LanguageCode::Arabic; ++validPairs; }
            else if (val == "en") { parsed.language = LanguageCode::English; ++validPairs; }
        } else if (key == "video_mode") {
            if (val == "1080p") { parsed.videoMode = PreferredVideoMode::Mode1080p; ++validPairs; }
            else if (val == "720p") { parsed.videoMode = PreferredVideoMode::Mode720p; ++validPairs; }
            else if (val == "auto") { parsed.videoMode = PreferredVideoMode::Auto; ++validPairs; }
        } else if (key == "analog_deadzone") {
            i32 v = 0;
            if (parseStrictInt(val, v)) {
                parsed.analogDeadzone = clampDeadzone(v);
                ++validPairs;
            }
        } else if (key == "overscan_percent") {
            i32 v = 0;
            if (parseStrictInt(val, v)) {
                parsed.overscanPercent = clampOverscan(v);
                ++validPairs;
            }
        } else if (key == "show_diagnostics") {
            if (val == "1" || val == "true") { parsed.showDiagnostics = true; ++validPairs; }
            else if (val == "0" || val == "false") { parsed.showDiagnostics = false; ++validPairs; }
        } else if (key == "safe_mode") {
            if (val == "1" || val == "true") { parsed.safeMode = true; ++validPairs; }
            else if (val == "0" || val == "false") { parsed.safeMode = false; ++validPairs; }
        }
    }

    if (validPairs == 0) {
        m_config = NexusConfig{};
        return false;
    }
    m_config = parsed;
    return true;
}

std::string ConfigManager::serializeToString() const {
    std::ostringstream oss;
    oss << "# NEXUS Configuration\n";
    oss << "language=" << (m_config.language == LanguageCode::Arabic ? "ar" : "en") << "\n";

    const char* vmode = "auto";
    if (m_config.videoMode == PreferredVideoMode::Mode1080p) vmode = "1080p";
    else if (m_config.videoMode == PreferredVideoMode::Mode720p) vmode = "720p";

    oss << "video_mode=" << vmode << "\n";
    oss << "analog_deadzone=" << static_cast<int>(m_config.analogDeadzone) << "\n";
    oss << "overscan_percent=" << static_cast<int>(m_config.overscanPercent) << "\n";
    oss << "show_diagnostics=" << (m_config.showDiagnostics ? 1 : 0) << "\n";
    oss << "safe_mode=" << (m_config.safeMode ? 1 : 0) << "\n";
    return oss.str();
}

Result ConfigManager::load(const StorageEngine& storage, const char* path, ErrorLog* log) {
    std::string raw;
    const Result r = storage.readTextFile(path, raw, StorageEngine::kMaxConfigFileBytes, log);
    if (!r.ok()) {
        m_config = NexusConfig{};
        return r;
    }
    if (!parseFromString(raw)) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::ParseError, "config",
                      "Corrupted config file; using safe default configuration.");
        }
        return Result::fail(ErrorCode::ParseError);
    }
    return Result::success();
}

Result ConfigManager::save(const StorageEngine& storage, const char* path, ErrorLog* log) const {
    return storage.writeTextFileAtomic(path, serializeToString(), false, log);
}

} // namespace nexus
