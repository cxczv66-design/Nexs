#include "catalog_provider.hpp"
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

class JsonCursor {
public:
    explicit JsonCursor(const std::string& src) noexcept : m_src(src) {}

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
                    case 'u': {
                        u32 cp = 0;
                        if (!parseHex4(cp)) return false;
                        appendUtf8(cp, out);
                        break;
                    }
                    default:
                        return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parseU64(u64& out) noexcept {
        skipWs();
        if (eof()) return false;
        const std::size_t start = m_pos;
        u64 acc = 0;
        while (!eof()) {
            const char c = m_src[m_pos];
            if (c < '0' || c > '9') break;
            const u64 d = static_cast<u64>(c - '0');
            if (acc > (UINT64_MAX - d) / 10u) return false;
            acc = acc * 10u + d;
            ++m_pos;
        }
        if (m_pos == start) return false;
        out = acc;
        return true;
    }

    bool parseBool(bool& out) noexcept {
        skipWs();
        if (m_src.compare(m_pos, 4, "true") == 0) {
            m_pos += 4;
            out = true;
            return true;
        }
        if (m_src.compare(m_pos, 5, "false") == 0) {
            m_pos += 5;
            out = false;
            return true;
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
            if (peek() == '}') {
                consume('}');
                return true;
            }
            while (!eof()) {
                std::string k;
                if (!parseString(k) || !consume(':')) return false;
                if (!skipValue(depth + 1)) return false;
                if (peek() == ',') {
                    consume(',');
                    continue;
                }
                if (peek() == '}') {
                    consume('}');
                    return true;
                }
                return false;
            }
            return false;
        }
        if (c == '[') {
            consume('[');
            if (peek() == ']') {
                consume(']');
                return true;
            }
            while (!eof()) {
                if (!skipValue(depth + 1)) return false;
                if (peek() == ',') {
                    consume(',');
                    continue;
                }
                if (peek() == ']') {
                    consume(']');
                    return true;
                }
                return false;
            }
            return false;
        }
        const std::size_t start = m_pos;
        while (!eof()) {
            const char p = m_src[m_pos];
            if (p == ',' || p == '}' || p == ']' || p == ' ' || p == '\t' || p == '\r' || p == '\n') {
                break;
            }
            ++m_pos;
        }
        return m_pos > start;
    }

private:
    bool parseHex4(u32& out) noexcept {
        out = 0;
        for (int i = 0; i < 4; ++i) {
            if (eof()) return false;
            const char c = getRaw();
            u32 nibble = 0;
            if (c >= '0' && c <= '9') nibble = static_cast<u32>(c - '0');
            else if (c >= 'a' && c <= 'f') nibble = static_cast<u32>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') nibble = static_cast<u32>(c - 'A' + 10);
            else return false;
            out = (out << 4) | nibble;
        }
        return true;
    }

    static void appendUtf8(u32 cp, std::string& out) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    const std::string& m_src;
    std::size_t m_pos{0};
};

StoreContentType parseContentType(const std::string& v) {
    const std::string low = toLowerAscii(v);
    if (low == "utility" || low == "utilities") return StoreContentType::Utility;
    if (low == "theme" || low == "themes") return StoreContentType::ThemePack;
    if (low == "demo" || low == "demonstration") return StoreContentType::DemoPackage;
    return StoreContentType::HomebrewApp;
}

InstallRequirement parseInstallRequirement(const std::string& v) {
    const std::string low = toLowerAscii(v);
    if (low == "manual_pkg" || low == "pkg_center") return InstallRequirement::ManualPkgViaPkgCenter;
    if (low == "archive_extract" || low == "hdd0_extract") return InstallRequirement::ArchiveExtractToHdd0;
    if (low == "internal_theme") return InstallRequirement::InternalThemeApply;
    return InstallRequirement::LocalDemoMetadataOnly;
}

AvailabilityState parseAvailability(const std::string& v, CatalogOrigin origin) {
    const std::string low = toLowerAscii(v);
    if (low == "remote_available" || low == "available") return AvailabilityState::RemoteAvailable;
    if (low == "offline_unavailable" || low == "offline") return AvailabilityState::OfflineUnavailable;
    if (low == "unsupported") return AvailabilityState::Unsupported;
    if (low == "local_demo_only" || low == "demo_metadata_only") return AvailabilityState::LocalDemoOnly;
    return (origin == CatalogOrigin::RemoteAuthorized)
               ? AvailabilityState::RemoteAvailable
               : AvailabilityState::LocalDemoOnly;
}

CatalogOrigin parseOrigin(const std::string& v, CatalogOrigin fallback) {
    const std::string low = toLowerAscii(v);
    if (low == "remote" || low == "remote_authorized") return CatalogOrigin::RemoteAuthorized;
    if (low == "local_demo" || low == "demo") return CatalogOrigin::LocalDemonstration;
    return fallback;
}

bool parseStoreItemObject(JsonCursor& cur, CatalogOrigin defaultOrigin, StoreCatalogItem& outItem) {
    if (!cur.consume('{')) return false;
    outItem = StoreCatalogItem{};
    outItem.origin = defaultOrigin;

    if (cur.peek() == '}') {
        cur.consume('}');
        return false; // empty item object invalid
    }

    std::string availStr;
    while (!cur.eof()) {
        std::string key;
        if (!cur.parseString(key) || !cur.consume(':')) return false;

        const char next = cur.peek();
        if (key == "sizeBytes") {
            if (!cur.parseU64(outItem.sizeBytes)) return false;
        } else if (key == "featured") {
            if (!cur.parseBool(outItem.featured)) return false;
        } else if (next == '"') {
            std::string val;
            if (!cur.parseString(val)) return false;
            if (key == "id") outItem.id = val;
            else if (key == "title") outItem.title = val;
            else if (key == "subtitle") outItem.subtitle = val;
            else if (key == "category") outItem.category = val;
            else if (key == "contentType") outItem.contentType = parseContentType(val);
            else if (key == "version") outItem.version = val;
            else if (key == "compatibility") outItem.compatibility = val;
            else if (key == "sourceAttribution") outItem.sourceAttribution = val;
            else if (key == "license") outItem.license = val;
            else if (key == "installRequirement") outItem.installRequirement = parseInstallRequirement(val);
            else if (key == "availability") availStr = val;
            else if (key == "origin") outItem.origin = parseOrigin(val, defaultOrigin);
            else if (key == "artworkPath") outItem.artworkPath = val;
            else if (key == "packageUrl") outItem.packageUrl = val;
            else if (key == "sha256") outItem.sha256 = val;
            else if (key == "description") outItem.description = val;
        } else {
            if (!cur.skipValue()) return false;
        }

        if (cur.peek() == ',') {
            cur.consume(',');
            continue;
        }
        if (cur.peek() == '}') {
            cur.consume('}');
            outItem.availability = parseAvailability(availStr, outItem.origin);
            if (!outItem.packageUrl.empty()) {
                ParsedUrl parsed;
                if (!NetworkEngine::parseHttpUrl(outItem.packageUrl, parsed)) {
                    return false;
                }
            }
            if (outItem.origin == CatalogOrigin::LocalDemonstration) {
                outItem.packageUrl.clear();
                outItem.availability = AvailabilityState::LocalDemoOnly;
            }
            return !outItem.id.empty() && !outItem.title.empty();
        }
        return false;
    }
    return false;
}

} // namespace

Result CatalogJsonParser::parseStoreCatalog(const std::string& jsonText,
                                            CatalogOrigin defaultOrigin,
                                            StoreCatalogDocument& outDoc,
                                            ErrorLog* log) noexcept {
    outDoc = StoreCatalogDocument{};
    outDoc.origin = defaultOrigin;

    if (jsonText.empty()) {
        return Result::fail(ErrorCode::ParseError);
    }
    if (jsonText.size() > kMaxCatalogJsonBytes) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::IoTooLarge,
                      "store", "Catalog JSON exceeded 4 MiB limit.");
        }
        return Result::fail(ErrorCode::IoTooLarge);
    }

    JsonCursor cur(jsonText);
    if (!cur.consume('{')) {
        return Result::fail(ErrorCode::ParseError);
    }

    bool sawItemsArray = false;
    if (cur.peek() != '}') {
        while (!cur.eof()) {
            std::string key;
            if (!cur.parseString(key) || !cur.consume(':')) {
                outDoc = StoreCatalogDocument{};
                return Result::fail(ErrorCode::ParseError);
            }

            const char next = cur.peek();
            if (key == "items") {
                if (!cur.consume('[')) {
                    outDoc = StoreCatalogDocument{};
                    return Result::fail(ErrorCode::ParseError);
                }
                sawItemsArray = true;
                if (cur.peek() != ']') {
                    while (!cur.eof()) {
                        if (outDoc.items.size() >= kMaxCatalogItems) {
                            if (log) {
                                log->push(ErrorSeverity::Warning, ErrorCode::IoTooLarge,
                                          "store", "Catalog exceeded max 4096 item cap.");
                            }
                            outDoc = StoreCatalogDocument{};
                            return Result::fail(ErrorCode::IoTooLarge);
                        }
                        StoreCatalogItem item;
                        if (!parseStoreItemObject(cur, outDoc.origin, item)) {
                            outDoc = StoreCatalogDocument{};
                            return Result::fail(ErrorCode::ParseError);
                        }
                        outDoc.items.push_back(item);
                        if (cur.peek() == ',') {
                            cur.consume(',');
                            continue;
                        }
                        if (cur.peek() == ']') {
                            cur.consume(']');
                            break;
                        }
                        outDoc = StoreCatalogDocument{};
                        return Result::fail(ErrorCode::ParseError);
                    }
                } else {
                    cur.consume(']');
                }
            } else if (next == '"') {
                std::string val;
                if (!cur.parseString(val)) {
                    outDoc = StoreCatalogDocument{};
                    return Result::fail(ErrorCode::ParseError);
                }
                if (key == "catalogName") outDoc.catalogName = val;
                else if (key == "sourceLabel") outDoc.sourceLabel = val;
                else if (key == "origin") outDoc.origin = parseOrigin(val, defaultOrigin);
            } else {
                if (!cur.skipValue()) {
                    outDoc = StoreCatalogDocument{};
                    return Result::fail(ErrorCode::ParseError);
                }
            }

            if (cur.peek() == ',') {
                cur.consume(',');
                continue;
            }
            if (cur.peek() == '}') {
                cur.consume('}');
                break;
            }
            outDoc = StoreCatalogDocument{};
            return Result::fail(ErrorCode::ParseError);
        }
    } else {
        cur.consume('}');
    }

    cur.skipWs();
    if (!cur.eof() || !sawItemsArray) {
        outDoc = StoreCatalogDocument{};
        return Result::fail(ErrorCode::ParseError);
    }

    return Result::success();
}

LocalDemoCatalogProvider::LocalDemoCatalogProvider(const StorageEngine& storage,
                                                   std::string relativePath) noexcept
    : m_storage(storage), m_relativePath(relativePath) {}

void LocalDemoCatalogProvider::buildBuiltInDemoCatalog(StoreCatalogDocument& outDoc) {
    outDoc = StoreCatalogDocument{};
    outDoc.catalogName = "NEXUS Offline Demonstration Catalog";
    outDoc.sourceLabel = "Built-in [DEMO] Metadata";
    outDoc.origin = CatalogOrigin::LocalDemonstration;

    StoreCatalogItem a;
    a.id = "DEMO_HB_SYS_DIAG";
    a.title = "[DEMO] Cell Telemetry Viewer";
    a.subtitle = "Open-Source Hardware Probe Sample";
    a.category = "Homebrew";
    a.version = "1.0.0-demo";
    a.compatibility = "CFW / HEN (PSL1GHT Userland)";
    a.sizeBytes = 1482752u;
    a.sourceAttribution = "NEXUS Demonstration Metadata";
    a.license = "MIT (Sample Metadata)";
    a.description = "Offline demonstration entry showing catalog schema and cover fallback.";
    a.contentType = StoreContentType::HomebrewApp;
    a.installRequirement = InstallRequirement::LocalDemoMetadataOnly;
    a.availability = AvailabilityState::LocalDemoOnly;
    a.origin = CatalogOrigin::LocalDemonstration;
    a.featured = true;
    outDoc.items.push_back(a);

    StoreCatalogItem b;
    b.id = "DEMO_UTIL_SFO_AUDIT";
    b.title = "[DEMO] PARAM.SFO Inspector";
    b.subtitle = "Metadata Validation Utility Entry";
    b.category = "Utilities";
    b.version = "0.9.4-demo";
    b.compatibility = "All PS3 CFW & HEN Consoles";
    b.sizeBytes = 921600u;
    b.sourceAttribution = "NEXUS Demonstration Metadata";
    b.license = "Apache-2.0 (Sample Metadata)";
    b.description = "Sample utility metadata entry with honest local demo status.";
    b.contentType = StoreContentType::Utility;
    b.installRequirement = InstallRequirement::LocalDemoMetadataOnly;
    b.availability = AvailabilityState::LocalDemoOnly;
    b.origin = CatalogOrigin::LocalDemonstration;
    outDoc.items.push_back(b);
}

Result LocalDemoCatalogProvider::loadCatalog(StoreCatalogDocument& outDoc, ErrorLog* log) noexcept {
    const std::string fullPath = m_storage.resolveAppPath(m_relativePath.c_str());
    std::string raw;
    if (m_storage.fileExists(fullPath.c_str())) {
        const Result readRes = m_storage.readTextFile(
            fullPath.c_str(), raw, CatalogJsonParser::kMaxCatalogJsonBytes, log);
        if (readRes.ok()) {
            const Result parseRes = CatalogJsonParser::parseStoreCatalog(
                raw, CatalogOrigin::LocalDemonstration, outDoc, log);
            if (parseRes.ok()) {
                return parseRes;
            }
        }
    }

    buildBuiltInDemoCatalog(outDoc);
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok,
                  "store", "Loaded built-in [DEMO] local catalog fallback.");
    }
    return Result::success();
}

RemoteCatalogProvider::RemoteCatalogProvider(NetworkEngine& network, std::string catalogUrl) noexcept
    : m_network(network), m_catalogUrl(catalogUrl) {}

Result RemoteCatalogProvider::loadCatalog(StoreCatalogDocument& outDoc, ErrorLog* log) noexcept {
    outDoc = StoreCatalogDocument{};
    if (m_catalogUrl.empty()) {
        return Result::fail(ErrorCode::InvalidUrl);
    }

    HttpRequest req;
    req.url = m_catalogUrl;
    req.maxResponseBytes = CatalogJsonParser::kMaxCatalogJsonBytes;

    const HttpResponse resp = m_network.getBlocking(req, log);
    if (!resp.ok()) {
        return Result::fail(resp.error != ErrorCode::Ok ? resp.error : ErrorCode::HttpError);
    }

    return CatalogJsonParser::parseStoreCatalog(
        resp.body, CatalogOrigin::RemoteAuthorized, outDoc, log);
}

} // namespace nexus
