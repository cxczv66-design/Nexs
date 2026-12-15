#include "free_play_module.hpp"
#include "../../source/core/nexus_error.hpp"

#include <cctype>

namespace nexus {

namespace {

std::string toLowerAscii(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return out;
}

bool containsCaseInsensitive(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    return toLowerAscii(haystack).find(toLowerAscii(needle)) != std::string::npos;
}

class FpCursor {
public:
    explicit FpCursor(const std::string& src) noexcept : m_src(src) {}

    void skipWs() noexcept {
        while (m_pos < m_src.size()) {
            const char c = m_src[m_pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++m_pos;
            } else {
                break;
            }
        }
    }

    bool eof() const noexcept { return m_pos >= m_src.size(); }
    char peek() noexcept {
        skipWs();
        return eof() ? '\0' : m_src[m_pos];
    }
    char getRaw() noexcept { return eof() ? '\0' : m_src[m_pos++]; }

    bool consume(char expected) noexcept {
        skipWs();
        if (!eof() && m_src[m_pos] == expected) {
            ++m_pos;
            return true;
        }
        return false;
    }

    bool parseString(std::string& out) {
        skipWs();
        if (eof() || m_src[m_pos] != '"') return false;
        ++m_pos;
        out.clear();
        while (!eof()) {
            const char c = getRaw();
            if (c == '"') return true;
            if (c == '\\') {
                if (eof()) return false;
                const char esc = getRaw();
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    default:   return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool skipValue(int depth = 0) noexcept {
        if (depth > 8) return false;
        const char c = peek();
        if (c == '\0') return false;
        if (c == '"') {
            std::string dummy;
            return parseString(dummy);
        }
        if (c == '{') {
            consume('{');
            if (peek() == '}') { consume('}'); return true; }
            while (!eof()) {
                std::string k;
                if (!parseString(k) || !consume(':') || !skipValue(depth + 1)) return false;
                if (peek() == ',') { consume(','); continue; }
                if (peek() == '}') { consume('}'); return true; }
                return false;
            }
            return false;
        }
        if (c == '[') {
            consume('[');
            if (peek() == ']') { consume(']'); return true; }
            while (!eof()) {
                if (!skipValue(depth + 1)) return false;
                if (peek() == ',') { consume(','); continue; }
                if (peek() == ']') { consume(']'); return true; }
                return false;
            }
            return false;
        }
        const std::size_t start = m_pos;
        while (!eof()) {
            const char p = m_src[m_pos];
            if (p == ',' || p == '}' || p == ']' || p == ' ' || p == '\t' || p == '\r' || p == '\n') break;
            ++m_pos;
        }
        return m_pos > start;
    }

private:
    const std::string& m_src;
    std::size_t m_pos{0};
};

FreePlayCategory parseCategory(const std::string& v) {
    const std::string low = toLowerAscii(v);
    if (low == "native_homebrew") return FreePlayCategory::NativeHomebrew;
    if (low == "verified_free_to_play") return FreePlayCategory::VerifiedFreeToPlay;
    if (low == "public_domain") return FreePlayCategory::PublicDomain;
    if (low == "open_source") return FreePlayCategory::OpenSource;
    if (low == "browser_based") return FreePlayCategory::BrowserBased;
    if (low == "streaming_service") return FreePlayCategory::StreamingService;
    return FreePlayCategory::NativeHomebrew;
}

ExecutionMethod parseExecutionMethod(const std::string& v) {
    const std::string low = toLowerAscii(v);
    if (low == "native_ps3_executable") return ExecutionMethod::NativePs3Executable;
    if (low == "requires_installation") return ExecutionMethod::RequiresInstallation;
    if (low == "requires_disc") return ExecutionMethod::RequiresDisc;
    if (low == "requires_external_service") return ExecutionMethod::RequiresExternalService;
    if (low == "not_currently_supported") return ExecutionMethod::NotCurrentlySupported;
    return ExecutionMethod::CatalogEntryOnly;
}

bool parseEntryObject(FpCursor& cur, FreePlayEntry& out) {
    if (!cur.consume('{')) return false;
    out = FreePlayEntry{};
    if (cur.peek() == '}') {
        cur.consume('}');
        return false;
    }

    while (!cur.eof()) {
        std::string key;
        if (!cur.parseString(key) || !cur.consume(':')) return false;

        if (cur.peek() == '"') {
            std::string val;
            if (!cur.parseString(val)) return false;
            if (key == "id") out.id = val;
            else if (key == "title") out.title = val;
            else if (key == "subtitle") out.subtitle = val;
            else if (key == "category") out.category = parseCategory(val);
            else if (key == "executionMethod") out.executionMethod = parseExecutionMethod(val);
            else if (key == "license") out.license = val;
            else if (key == "origin") out.origin = val;
            else if (key == "compatibility") out.compatibility = val;
            else if (key == "artworkPath") out.artworkPath = val;
            else if (key == "executablePath") out.executablePath = val;
            else if (key == "supportNotice") out.supportNotice = val;
            else if (key == "description") out.description = val;
        } else {
            if (!cur.skipValue()) return false;
        }

        if (cur.peek() == ',') {
            cur.consume(',');
            continue;
        }
        if (cur.peek() == '}') {
            cur.consume('}');
            out.executableVerified = false;
            return !out.id.empty() && !out.title.empty();
        }
        return false;
    }
    return false;
}

} // namespace

void FreePlayModule::buildBuiltInCatalog() {
    m_entries.clear();

    auto make = [](const char* id, const char* title, const char* sub,
                   FreePlayCategory cat, ExecutionMethod method,
                   const char* lic, const char* notice) {
        FreePlayEntry e;
        e.id = id;
        e.title = title;
        e.subtitle = sub;
        e.category = cat;
        e.executionMethod = method;
        e.license = lic;
        e.origin = "local_demo";
        e.supportNotice = notice;
        e.description = notice;
        return e;
    };

    m_entries.push_back(make("FP_HB_REF", "[DEMO] Homebrew Arcade Reference",
                             "Native Homebrew Category", FreePlayCategory::NativeHomebrew,
                             ExecutionMethod::RequiresInstallation, "MIT",
                             "Requires verified local homebrew installation."));
    m_entries.push_back(make("FP_F2P_REF", "[CATALOG] Free-to-Play Client Model",
                             "Verified Free-to-Play Category", FreePlayCategory::VerifiedFreeToPlay,
                             ExecutionMethod::RequiresExternalService, "Publisher Terms",
                             "External publisher server and account required."));
    m_entries.push_back(make("FP_PD_REF", "[CATALOG] Public Domain Ruleset",
                             "Public-Domain Category", FreePlayCategory::PublicDomain,
                             ExecutionMethod::CatalogEntryOnly, "CC0 / Public Domain",
                             "Metadata reference entry only."));
    m_entries.push_back(make("FP_OSS_REF", "[CATALOG] Open-Source Retro Port",
                             "Open-Source Category", FreePlayCategory::OpenSource,
                             ExecutionMethod::RequiresInstallation, "GPL-2.0 / MIT",
                             "Requires user-supplied compiled PS3 port."));
    m_entries.push_back(make("FP_WEB_REF", "[UNSUPPORTED] WebGL Showcase",
                             "Browser-Based Category", FreePlayCategory::BrowserBased,
                             ExecutionMethod::NotCurrentlySupported, "Web Standard",
                             "Not currently supported on PS3 native homebrew."));
    m_entries.push_back(make("FP_STREAM_REF", "[UNSUPPORTED] Cloud Streaming Client",
                             "Streaming Service Category", FreePlayCategory::StreamingService,
                             ExecutionMethod::NotCurrentlySupported, "External Service",
                             "Cloud video streaming is not supported on PS3."));
}

Result FreePlayModule::loadFromJson(const std::string& jsonText, ErrorLog* log) noexcept {
    if (jsonText.empty()) return Result::fail(ErrorCode::ParseError);
    if (jsonText.size() > kMaxJsonBytes) return Result::fail(ErrorCode::IoTooLarge);

    std::vector<FreePlayEntry> parsed;
    FpCursor cur(jsonText);
    if (!cur.consume('{')) return Result::fail(ErrorCode::ParseError);

    bool sawItems = false;
    if (cur.peek() != '}') {
        while (!cur.eof()) {
            std::string key;
            if (!cur.parseString(key) || !cur.consume(':')) {
                return Result::fail(ErrorCode::ParseError);
            }
            if (key == "items") {
                if (!cur.consume('[')) return Result::fail(ErrorCode::ParseError);
                sawItems = true;
                if (cur.peek() != ']') {
                    while (!cur.eof()) {
                        if (parsed.size() >= kMaxEntries) {
                            return Result::fail(ErrorCode::IoTooLarge);
                        }
                        FreePlayEntry entry;
                        if (!parseEntryObject(cur, entry)) {
                            return Result::fail(ErrorCode::ParseError);
                        }
                        parsed.push_back(entry);
                        if (cur.peek() == ',') { cur.consume(','); continue; }
                        if (cur.peek() == ']') { cur.consume(']'); break; }
                        return Result::fail(ErrorCode::ParseError);
                    }
                } else {
                    cur.consume(']');
                }
            } else {
                if (!cur.skipValue()) return Result::fail(ErrorCode::ParseError);
            }

            if (cur.peek() == ',') { cur.consume(','); continue; }
            if (cur.peek() == '}') { cur.consume('}'); break; }
            return Result::fail(ErrorCode::ParseError);
        }
    } else {
        cur.consume('}');
    }

    cur.skipWs();
    if (!cur.eof() || !sawItems) {
        return Result::fail(ErrorCode::ParseError);
    }

    m_entries.swap(parsed);
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok,
                  "free_play", "Loaded Free Play directory catalog.");
    }
    return Result::success();
}

Result FreePlayModule::loadLocalCatalog(const StorageEngine& storage, ErrorLog* log) noexcept {
    const std::string fullPath = storage.resolveAppPath("assets/catalog/free_play_demo.json");
    std::string raw;
    if (storage.fileExists(fullPath.c_str()) &&
        storage.readTextFile(fullPath.c_str(), raw, kMaxJsonBytes, log).ok() &&
        loadFromJson(raw, log).ok()) {
        return Result::success();
    }

    buildBuiltInCatalog();
    return Result::success();
}

std::vector<std::size_t> FreePlayModule::queryIndices(FreePlayCategoryFilter filter,
                                                      const std::string& searchQuery) const {
    std::vector<std::size_t> out;
    out.reserve(m_entries.size());
    for (std::size_t i = 0; i < m_entries.size(); ++i) {
        const FreePlayEntry& e = m_entries[i];
        if (filter != FreePlayCategoryFilter::All) {
            const auto target = static_cast<FreePlayCategory>(static_cast<u8>(filter) - 1);
            if (e.category != target) continue;
        }
        if (!searchQuery.empty() &&
            !containsCaseInsensitive(e.title, searchQuery) &&
            !containsCaseInsensitive(e.subtitle, searchQuery) &&
            !containsCaseInsensitive(e.license, searchQuery)) {
            continue;
        }
        out.push_back(i);
    }
    return out;
}

const char* FreePlayModule::categoryLocKey(FreePlayCategory cat) noexcept {
    switch (cat) {
        case FreePlayCategory::NativeHomebrew:     return "free_play.cat_homebrew";
        case FreePlayCategory::VerifiedFreeToPlay: return "free_play.cat_f2p";
        case FreePlayCategory::PublicDomain:       return "free_play.cat_public_domain";
        case FreePlayCategory::OpenSource:         return "free_play.cat_open_source";
        case FreePlayCategory::BrowserBased:       return "free_play.cat_browser";
        case FreePlayCategory::StreamingService:   return "free_play.cat_streaming";
        default:                                   return "free_play.cat_homebrew";
    }
}

const char* FreePlayModule::filterLocKey(FreePlayCategoryFilter filter) noexcept {
    if (filter == FreePlayCategoryFilter::All) return "free_play.cat_all";
    return categoryLocKey(static_cast<FreePlayCategory>(static_cast<u8>(filter) - 1));
}

const char* FreePlayModule::executionMethodLocKey(ExecutionMethod method) noexcept {
    switch (method) {
        case ExecutionMethod::NativePs3Executable:     return "free_play.exec_native";
        case ExecutionMethod::RequiresInstallation:    return "free_play.exec_install";
        case ExecutionMethod::RequiresDisc:            return "free_play.exec_disc";
        case ExecutionMethod::RequiresExternalService: return "free_play.exec_external";
        case ExecutionMethod::CatalogEntryOnly:        return "free_play.exec_catalog";
        case ExecutionMethod::NotCurrentlySupported:
        default:                                       return "free_play.exec_unsupported";
    }
}

const char* FreePlayModule::actionLabelLocKey(const FreePlayEntry& entry) noexcept {
    if (entry.isLaunchable()) {
        return "free_play.action_launch";
    }
    return "free_play.action_details";
}

} // namespace nexus
