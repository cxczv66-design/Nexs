#include "game_library.hpp"
#include "param_sfo.hpp"
#include "../../source/compatibility/compat_layer.hpp"
#include "../../source/core/nexus_error.hpp"
#include "../../source/storage/storage_engine.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <dirent.h>
#include <sstream>
#include <sys/stat.h>

namespace nexus {

namespace {

bool parseStrictU64(const std::string& s, u64& out) noexcept {
    if (s.empty()) return false;
    u64 val = 0;
    for (unsigned char ch : s) {
        if (!std::isdigit(ch)) return false;
        const u64 d = static_cast<u64>(ch - '0');
        if (val > (0xFFFFFFFFFFFFFFFFull - d) / 10ull) return false;
        val = val * 10ull + d;
    }
    out = val;
    return true;
}

bool parseStrictU32(const std::string& s, u32& out) noexcept {
    u64 tmp = 0;
    if (!parseStrictU64(s, tmp) || tmp > 0xFFFFFFFFull) return false;
    out = static_cast<u32>(tmp);
    return true;
}

bool isDirectory(const std::string& path) noexcept {
    if (!CompatibilityLayer::isPathSafeForRead(path.c_str())) return false;
    struct stat st {};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool isRegularFile(const std::string& path, u64* outSize = nullptr) noexcept {
    if (!CompatibilityLayer::isPathSafeForRead(path.c_str())) return false;
    struct stat st {};
    if (::stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        return false;
    }
    if (outSize && st.st_size >= 0) {
        *outSize = static_cast<u64>(st.st_size);
    }
    return true;
}

std::string toLowerAscii(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return out;
}

bool endsWithNoCase(const std::string& s, const char* suffix) {
    const std::string sl = toLowerAscii(s);
    const std::string suf = toLowerAscii(suffix);
    if (sl.size() < suf.size()) return false;
    return sl.compare(sl.size() - suf.size(), suf.size(), suf) == 0;
}

// Bounded shallow directory size sum (depth <= 2) so huge JB folders never freeze scanning
u64 measureFolderSizeBounded(const std::string& dirPath, int depth) noexcept {
    if (depth > 2 || !CompatibilityLayer::isPathSafeForRead(dirPath.c_str())) return 0;
    DIR* dir = ::opendir(dirPath.c_str());
    if (!dir) return 0;
    u64 total = 0;
    std::size_t entries = 0;
    while (struct dirent* ent = ::readdir(dir)) {
        if (entries++ > 512) break;
        const char* name = ent->d_name;
        if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) continue;
        const std::string child = dirPath + "/" + name;
        struct stat st {};
        if (::stat(child.c_str(), &st) != 0) continue;
        if (S_ISREG(st.st_mode) && st.st_size > 0) {
            total += static_cast<u64>(st.st_size);
        } else if (S_ISDIR(st.st_mode) && depth < 2) {
            total += measureFolderSizeBounded(child, depth + 1);
        }
    }
    ::closedir(dir);
    return total;
}

GameSource classifySourceFromRoot(const std::string& root, bool isIso) noexcept {
    if (root.find("/dev_usb") != std::string::npos) return GameSource::UsbFat32;
    if (isIso) return GameSource::Hdd0Iso;
    if (root.find("/dev_hdd0/game") != std::string::npos) return GameSource::Hdd0NpDrm;
    if (root.find("/dev_hdd0") != std::string::npos) return GameSource::Hdd0Folder;
    return GameSource::Hdd0Folder;
}

std::string sanitizeTsvField(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' ';
    }
    return out;
}

std::string sanitizePathToken(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char ch : s) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '_' || ch == '-') {
            out.push_back(static_cast<char>(ch));
        } else {
            out.push_back('_');
        }
    }
    return out.empty() ? std::string("catalog") : out;
}

GameRegion parseRegionString(const std::string& s) noexcept {
    const std::string low = toLowerAscii(s);
    if (low == "usa" || low == "us" || low == "ntsc-u") return GameRegion::Usa;
    if (low == "eur" || low == "eu" || low == "pal") return GameRegion::Eur;
    if (low == "jpn" || low == "jp" || low == "ntsc-j") return GameRegion::Jpn;
    if (low == "asia" || low == "as") return GameRegion::Asia;
    return GameRegion::Unknown;
}

// Lightweight exception-free JSON cursor for large external game library manifests
class LibJsonCursor {
public:
    explicit LibJsonCursor(const std::string& src) noexcept : m_src(src) {}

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

bool parseManifestGameObject(LibJsonCursor& cur,
                             const std::string& resolvedSourceTag,
                             std::size_t seqIndex,
                             LibraryGame& outGame) {
    if (!cur.consume('{')) return false;
    outGame = LibraryGame{};
    outGame.source = GameSource::MergedCatalog;
    outGame.catalogTag = resolvedSourceTag;

    if (cur.peek() == '}') {
        cur.consume('}');
        return false;
    }

    std::string regionStr;
    std::string idFallback;
    while (!cur.eof()) {
        std::string key;
        if (!cur.parseString(key) || !cur.consume(':')) return false;

        const char next = cur.peek();
        if (key == "sizeBytes") {
            if (!cur.parseU64(outGame.sizeBytes)) return false;
        } else if (key == "lastPlayedEpoch") {
            if (!cur.parseU64(outGame.lastPlayedEpoch)) return false;
        } else if (key == "favorite") {
            if (!cur.parseBool(outGame.favorite)) return false;
        } else if (next == '"') {
            std::string val;
            if (!cur.parseString(val)) return false;
            if (key == "titleId") outGame.titleId = val;
            else if (key == "id") idFallback = val;
            else if (key == "title") outGame.title = val;
            else if (key == "path") outGame.path = val;
            else if (key == "coverPath" || key == "artworkPath") outGame.coverPath = val;
            else if (key == "locationLabel" || key == "location") outGame.locationLabel = val;
            else if (key == "region") regionStr = val;
            else if (key == "catalogTag") outGame.catalogTag = val;
        } else {
            if (!cur.skipValue()) return false;
        }

        if (cur.peek() == ',') {
            cur.consume(',');
            continue;
        }
        if (cur.peek() == '}') {
            cur.consume('}');
            if (outGame.titleId.empty()) outGame.titleId = idFallback;
            if (outGame.title.empty()) return false;
            if (outGame.titleId.empty()) {
                char autoId[32];
                std::snprintf(autoId, sizeof(autoId), "MRG%06zu", seqIndex);
                outGame.titleId = autoId;
            }
            if (outGame.path.empty()) {
                outGame.path = "merged://" + sanitizePathToken(resolvedSourceTag) + "/" +
                               sanitizePathToken(outGame.titleId);
            }
            if (outGame.locationLabel.empty()) {
                outGame.locationLabel = std::string("Merged: ") +
                                        (outGame.catalogTag.empty() ? resolvedSourceTag : outGame.catalogTag);
            }
            if (!regionStr.empty()) {
                outGame.region = parseRegionString(regionStr);
            }
            if (outGame.region == GameRegion::Unknown) {
                outGame.region = GameLibrary::inferRegionFromTitleId(outGame.titleId);
            }
            return true;
        }
        return false;
    }
    return false;
}

} // namespace

GameLibrary::GameLibrary() noexcept {
    m_scanRoots = {
        "/dev_hdd0/GAMES",
        "/dev_hdd0/GAMEZ",
        "/dev_hdd0/game",
        "/dev_hdd0/PS3ISO",
        "/dev_hdd0/PS2ISO",
        "/dev_hdd0/PSPISO",
        "/dev_hdd0/PSXISO",
        "/dev_usb000/GAMES",
        "/dev_usb000/PS3ISO",
        "/dev_usb000/PS2ISO",
        "/dev_usb000/PSPISO",
        "/dev_usb000/PSXISO",
        "/dev_usb001/GAMES",
        "/dev_usb001/PS3ISO",
        "/dev_usb002/GAMES",
        "/dev_usb002/PS3ISO",
        "/dev_usb003/GAMES",
        "/dev_usb003/PS3ISO"
    };
}

void GameLibrary::setScanRoots(const std::vector<std::string>& roots) {
    m_scanRoots = roots;
}

GameRegion GameLibrary::inferRegionFromTitleId(const std::string& titleId) noexcept {
    if (titleId.size() < 4) return GameRegion::Unknown;
    std::string p = titleId.substr(0, 4);
    for (char& c : p) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    if (p == "BLUS" || p == "BCUS" || p == "NPUB" || p == "NPUA" || p == "SLUS" || p == "SCUS") return GameRegion::Usa;
    if (p == "BLES" || p == "BCES" || p == "NPEB" || p == "NPEA" || p == "SLES" || p == "SCES") return GameRegion::Eur;
    if (p == "BLJM" || p == "BLJS" || p == "BCJS" || p == "BCJM" || p == "NPJB" || p == "NPJA" || p == "SLPS" || p == "SLPM") return GameRegion::Jpn;
    if (p == "BLAS" || p == "BCAS" || p == "NPHB" || p == "NPHA") return GameRegion::Asia;
    return GameRegion::Unknown;
}

const char* GameLibrary::regionName(GameRegion region) noexcept {
    switch (region) {
        case GameRegion::All:     return "ALL";
        case GameRegion::Usa:     return "USA";
        case GameRegion::Eur:     return "EUR";
        case GameRegion::Jpn:     return "JPN";
        case GameRegion::Asia:    return "ASIA";
        case GameRegion::Unknown:
        default:                  return "N/A";
    }
}

const char* GameLibrary::sourceLocationLabel(GameSource src) noexcept {
    switch (src) {
        case GameSource::Hdd0Iso:       return "HDD0 / PS3ISO";
        case GameSource::Hdd0Folder:    return "HDD0 / GAMES";
        case GameSource::Hdd0NpDrm:     return "HDD0 / game";
        case GameSource::UsbFat32:      return "USB FAT32";
        case GameSource::OpticalBdvd:   return "BDVD";
        case GameSource::RemoteStore:   return "Remote";
        case GameSource::MergedCatalog: return "Merged Catalog";
        case GameSource::Unknown:
        default:                        return "Local";
    }
}

std::string GameLibrary::formatSizeHuman(u64 bytes) {
    if (bytes == 0) return "Size Unknown";
    char buf[32];
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    if (mb >= 1024.0) {
        std::snprintf(buf, sizeof(buf), "%.2f GB", mb / 1024.0);
    } else if (mb >= 1.0) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", mb);
    } else {
        std::snprintf(buf, sizeof(buf), "%llu KB", static_cast<unsigned long long>((bytes + 1023u) / 1024u));
    }
    return std::string(buf);
}

bool GameLibrary::extractTitleIdFromString(const std::string& text, std::string& outId) const {
    outId.clear();
    if (text.size() < 9) return false;
    for (std::size_t i = 0; i + 9 <= text.size(); ++i) {
        const char c0 = static_cast<char>(std::toupper(static_cast<unsigned char>(text[i])));
        const char c1 = static_cast<char>(std::toupper(static_cast<unsigned char>(text[i + 1])));
        const char c2 = static_cast<char>(std::toupper(static_cast<unsigned char>(text[i + 2])));
        const char c3 = static_cast<char>(std::toupper(static_cast<unsigned char>(text[i + 3])));
        if ((c0 == 'B' || c0 == 'N' || c0 == 'S') &&
            std::isalpha(static_cast<unsigned char>(c1)) &&
            std::isalpha(static_cast<unsigned char>(c2)) &&
            std::isalpha(static_cast<unsigned char>(c3))) {
            bool digitsOk = true;
            for (std::size_t d = 4; d < 9; ++d) {
                if (!std::isdigit(static_cast<unsigned char>(text[i + d]))) {
                    digitsOk = false;
                    break;
                }
            }
            if (digitsOk) {
                outId.push_back(c0);
                outId.push_back(c1);
                outId.push_back(c2);
                outId.push_back(c3);
                outId.append(text.substr(i + 4, 5));
                return true;
            }
        }
    }
    return false;
}

void GameLibrary::rebuildLookupMaps() {
    m_indexByTitleId.clear();
    m_indexByPath.clear();
    m_indexByTitleId.reserve(m_games.size());
    m_indexByPath.reserve(m_games.size());

    for (std::size_t i = 0; i < m_games.size(); ++i) {
        LibraryGame& g = m_games[i];
        g.titleLower = toLowerAscii(g.title);
        g.titleIdLower = toLowerAscii(g.titleId);
        if (!g.titleIdLower.empty() && g.titleIdLower != "unkn00000") {
            m_indexByTitleId.emplace(g.titleIdLower, i);
        }
        if (!g.path.empty()) {
            m_indexByPath.emplace(g.path, i);
        }
    }
}

void GameLibrary::upsertGame(LibraryGame&& game) {
    game.titleLower = toLowerAscii(game.title);
    game.titleIdLower = toLowerAscii(game.titleId);
    if (game.locationLabel.empty()) {
        game.locationLabel = sourceLocationLabel(game.source);
    }

    std::size_t existingIdx = m_games.size();
    if (!game.titleIdLower.empty() && game.titleIdLower != "unkn00000") {
        const auto it = m_indexByTitleId.find(game.titleIdLower);
        if (it != m_indexByTitleId.end()) {
            existingIdx = it->second;
        }
    }
    if (existingIdx == m_games.size() && !game.path.empty()) {
        const auto it = m_indexByPath.find(game.path);
        if (it != m_indexByPath.end()) {
            existingIdx = it->second;
        }
    }

    if (existingIdx < m_games.size()) {
        LibraryGame& existing = m_games[existingIdx];
        existing.duplicateDetected = true;
        ++existing.duplicateCount;
        ++m_duplicatesMerged;
        if (existing.coverPath.empty() && !game.coverPath.empty()) {
            existing.coverPath = game.coverPath;
        }
        if (existing.sizeBytes == 0 && game.sizeBytes > 0) {
            existing.sizeBytes = game.sizeBytes;
        }
        if (existing.catalogTag.empty() && !game.catalogTag.empty()) {
            existing.catalogTag = game.catalogTag;
        }
        if (game.favorite) {
            existing.favorite = true;
        }
        if (game.lastPlayedEpoch > existing.lastPlayedEpoch) {
            existing.lastPlayedEpoch = game.lastPlayedEpoch;
        }
        ++m_revision;
        return;
    }

    if (m_games.size() >= kMaxTotalGames) {
        return;
    }

    const std::size_t newIdx = m_games.size();
    m_games.push_back(std::move(game));
    const LibraryGame& inserted = m_games[newIdx];
    if (!inserted.titleIdLower.empty() && inserted.titleIdLower != "unkn00000") {
        m_indexByTitleId.emplace(inserted.titleIdLower, newIdx);
    }
    if (!inserted.path.empty()) {
        m_indexByPath.emplace(inserted.path, newIdx);
    }
    ++m_revision;
}

void GameLibrary::beginScan(ErrorLog* log) {
    m_pending.clear();

    // Preserve merged catalog entries across local drive rescans
    std::vector<LibraryGame> preservedMerged;
    for (auto& g : m_games) {
        if (g.source == GameSource::MergedCatalog) {
            g.duplicateDetected = false;
            g.duplicateCount = 1;
            preservedMerged.push_back(std::move(g));
        }
    }
    m_games = std::move(preservedMerged);
    rebuildLookupMaps();

    m_scanProcessed = 0;
    m_scanTotal = 0;
    m_duplicatesMerged = 0;
    m_scanning = true;
    ++m_revision;

    for (const std::string& root : m_scanRoots) {
        if (!isDirectory(root)) continue;
        DIR* dir = ::opendir(root.c_str());
        if (!dir) continue;

        std::size_t cap = 0;
        while (struct dirent* ent = ::readdir(dir)) {
            if (cap++ >= kMaxEntriesPerRoot) break;
            if (m_pending.size() >= kMaxTotalGames * 2u) break;
            const char* name = ent->d_name;
            if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) continue;
            if (std::string(name) == "NEXUS0001") continue; // Do not list NEXUS itself as a game

            const std::string full = root + "/" + name;
            if (isDirectory(full)) {
                m_pending.push_back(ScanCandidate{
                    root, name, full, classifySourceFromRoot(root, false), false
                });
            } else if (endsWithNoCase(name, ".iso") && isRegularFile(full)) {
                m_pending.push_back(ScanCandidate{
                    root, name, full, classifySourceFromRoot(root, true), true
                });
            }
        }
        ::closedir(dir);
    }

    m_scanTotal = m_pending.size();
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "library",
                  m_scanTotal > 0 ? "Queued game library scan candidates."
                                  : "No readable game entries found in configured roots.");
    }
    if (m_pending.empty()) {
        m_scanning = false;
    }
}

void GameLibrary::ingestCandidate(const ScanCandidate& cand, ErrorLog* log) {
    LibraryGame game;
    game.path = cand.fullPath;
    game.source = cand.sourceHint;
    game.locationLabel = sourceLocationLabel(cand.sourceHint);

    if (cand.isIso) {
        u64 fileBytes = 0;
        isRegularFile(cand.fullPath, &fileBytes);
        game.sizeBytes = fileBytes;
        std::string stem = cand.entryName;
        if (stem.size() > 4) stem = stem.substr(0, stem.size() - 4);
        game.title = stem;
        extractTitleIdFromString(cand.entryName, game.titleId);
    } else {
        const std::string sfoNested = cand.fullPath + "/PS3_GAME/PARAM.SFO";
        const std::string sfoDirect = cand.fullPath + "/PARAM.SFO";
        ParamSfoMetadata sfo;
        if (isRegularFile(sfoNested)) {
            ParamSfoParser::parseFile(sfoNested.c_str(), sfo, log);
        } else if (isRegularFile(sfoDirect)) {
            ParamSfoParser::parseFile(sfoDirect.c_str(), sfo, log);
        }

        // Skip non-game / save / utility directories under /dev_hdd0/game unless valid SFO/titleId
        if (cand.sourceHint == GameSource::Hdd0NpDrm && !sfo.valid) {
            return;
        }
        if (sfo.valid && !sfo.category.empty() && sfo.category == "GD") {
            // Game Data (patch/DLC) rather than bootable game
            return;
        }

        game.title = !sfo.title.empty() ? sfo.title : cand.entryName;
        if (!sfo.titleId.empty()) {
            game.titleId = sfo.titleId;
        } else {
            extractTitleIdFromString(cand.entryName, game.titleId);
        }
        if (game.titleId.empty()) {
            game.titleId = cand.entryName.substr(0, 12);
        }

        const std::string iconNested = cand.fullPath + "/PS3_GAME/ICON0.PNG";
        const std::string iconDirect = cand.fullPath + "/ICON0.PNG";
        if (isRegularFile(iconNested)) game.coverPath = iconNested;
        else if (isRegularFile(iconDirect)) game.coverPath = iconDirect;

        game.sizeBytes = measureFolderSizeBounded(cand.fullPath, 0);
    }

    if (game.titleId.empty()) {
        game.titleId = "UNKN00000";
    }
    game.region = inferRegionFromTitleId(game.titleId);
    upsertGame(std::move(game));
}

bool GameLibrary::stepScan(std::size_t maxEntriesPerFrame, ErrorLog* log) {
    if (!m_scanning) return false;
    const std::size_t batch = (maxEntriesPerFrame == 0) ? 1 : maxEntriesPerFrame;
    std::size_t count = 0;

    while (m_scanProcessed < m_pending.size() && count < batch) {
        ingestCandidate(m_pending[m_scanProcessed], log);
        ++m_scanProcessed;
        ++count;
    }

    if (m_scanProcessed >= m_pending.size()) {
        m_pending.clear();
        m_scanning = false;
        applyUserPrefsToGames();
    }
    return m_scanning;
}

void GameLibrary::cancelScan(ErrorLog* log) noexcept {
    if (!m_scanning && m_pending.empty()) return;
    m_pending.clear();
    m_scanning = false;
    m_scanProcessed = 0;
    m_scanTotal = 0;
    applyUserPrefsToGames();
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "library",
                  "Game library scan cancelled cleanly.");
    }
}

Result GameLibrary::mergeManifestJson(const std::string& jsonText,
                                      const std::string& sourceTag,
                                      LibraryMergeSummary& outSummary,
                                      ErrorLog* log) {
    outSummary = LibraryMergeSummary{};
    outSummary.sourceTag = sourceTag.empty() ? std::string("External Catalog") : sourceTag;

    if (jsonText.empty()) {
        return Result::fail(ErrorCode::ParseError);
    }
    if (jsonText.size() > kMaxManifestJsonBytes) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::IoTooLarge, "library",
                      "External library manifest exceeded 4 MiB limit.");
        }
        return Result::fail(ErrorCode::IoTooLarge);
    }

    LibJsonCursor cur(jsonText);
    if (!cur.consume('{')) {
        return Result::fail(ErrorCode::ParseError);
    }

    std::string detectedName = outSummary.sourceTag;
    std::vector<LibraryGame> parsedGames;
    bool sawArray = false;

    if (cur.peek() != '}') {
        while (!cur.eof()) {
            std::string key;
            if (!cur.parseString(key) || !cur.consume(':')) {
                return Result::fail(ErrorCode::ParseError);
            }

            if (key == "items" || key == "games") {
                if (!cur.consume('[')) {
                    return Result::fail(ErrorCode::ParseError);
                }
                sawArray = true;
                if (cur.peek() != ']') {
                    while (!cur.eof()) {
                        if (parsedGames.size() >= kMaxTotalGames) {
                            if (log) {
                                log->push(ErrorSeverity::Warning, ErrorCode::IoTooLarge, "library",
                                          "Merged manifest hit 16384 title library cap.");
                            }
                            return Result::fail(ErrorCode::IoTooLarge);
                        }
                        LibraryGame g;
                        if (!parseManifestGameObject(cur, detectedName, parsedGames.size() + 1u, g)) {
                            return Result::fail(ErrorCode::ParseError);
                        }
                        parsedGames.push_back(std::move(g));
                        if (cur.peek() == ',') {
                            cur.consume(',');
                            continue;
                        }
                        if (cur.peek() == ']') {
                            cur.consume(']');
                            break;
                        }
                        return Result::fail(ErrorCode::ParseError);
                    }
                } else {
                    cur.consume(']');
                }
            } else if (cur.peek() == '"') {
                std::string val;
                if (!cur.parseString(val)) {
                    return Result::fail(ErrorCode::ParseError);
                }
                if ((key == "catalogName" || key == "sourceLabel") && !val.empty() && sourceTag.empty()) {
                    detectedName = val;
                    outSummary.sourceTag = val;
                }
            } else {
                if (!cur.skipValue()) {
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
            return Result::fail(ErrorCode::ParseError);
        }
    } else {
        cur.consume('}');
    }

    cur.skipWs();
    if (!cur.eof() || !sawArray) {
        return Result::fail(ErrorCode::ParseError);
    }

    const std::size_t beforeCount = m_games.size();
    const std::size_t beforeDups = m_duplicatesMerged;
    for (auto& g : parsedGames) {
        if (g.catalogTag.empty()) {
            g.catalogTag = outSummary.sourceTag;
        }
        upsertGame(std::move(g));
    }
    const std::size_t afterCount = m_games.size();
    const std::size_t afterDups = m_duplicatesMerged;

    outSummary.addedCount = (afterCount >= beforeCount) ? (afterCount - beforeCount) : 0;
    outSummary.mergedCount = (afterDups >= beforeDups) ? (afterDups - beforeDups) : 0;
    m_mergedSources.push_back(outSummary);
    applyUserPrefsToGames();

    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "library",
                  "Merged external library manifest into GameLibrary.");
    }
    return Result::success();
}

Result GameLibrary::mergeManifestFile(const StorageEngine& storage,
                                      const char* path,
                                      const std::string& sourceTag,
                                      LibraryMergeSummary& outSummary,
                                      ErrorLog* log) {
    outSummary = LibraryMergeSummary{};
    std::string raw;
    const Result r = storage.readTextFile(path, raw, kMaxManifestJsonBytes, log);
    if (!r.ok()) return r;
    return mergeManifestJson(raw, sourceTag, outSummary, log);
}

void GameLibrary::clearMergedEntries() {
    std::vector<LibraryGame> kept;
    kept.reserve(m_games.size());
    for (auto& g : m_games) {
        if (g.source != GameSource::MergedCatalog) {
            kept.push_back(std::move(g));
        }
    }
    m_games = std::move(kept);
    m_mergedSources.clear();
    rebuildLookupMaps();
    ++m_revision;
}

UserGamePref& GameLibrary::ensurePref(const std::string& titleId) {
    for (auto& p : m_prefs) {
        if (p.titleId == titleId) return p;
    }
    m_prefs.push_back(UserGamePref{titleId, false, 0, 0});
    return m_prefs.back();
}

void GameLibrary::applyUserPrefsToGames() {
    if (m_prefs.empty() || m_games.empty()) return;
    std::unordered_map<std::string, std::size_t> prefMap;
    prefMap.reserve(m_prefs.size());
    for (std::size_t i = 0; i < m_prefs.size(); ++i) {
        prefMap.emplace(toLowerAscii(m_prefs[i].titleId), i);
    }
    for (auto& g : m_games) {
        const auto it = prefMap.find(g.titleIdLower.empty() ? toLowerAscii(g.titleId) : g.titleIdLower);
        if (it != prefMap.end()) {
            const UserGamePref& p = m_prefs[it->second];
            g.favorite = p.favorite;
            g.lastPlayedEpoch = p.lastPlayedEpoch;
            g.playCount = p.playCount;
        }
    }
    ++m_revision;
}

bool GameLibrary::toggleFavorite(const std::string& titleId) {
    if (titleId.empty()) return false;
    UserGamePref& pref = ensurePref(titleId);
    pref.favorite = !pref.favorite;
    const std::string keyLower = toLowerAscii(titleId);
    const auto it = m_indexByTitleId.find(keyLower);
    if (it != m_indexByTitleId.end() && it->second < m_games.size()) {
        m_games[it->second].favorite = pref.favorite;
    } else {
        for (auto& g : m_games) {
            if (g.titleId == titleId) {
                g.favorite = pref.favorite;
            }
        }
    }
    ++m_revision;
    return pref.favorite;
}

bool GameLibrary::markPlayed(const std::string& titleId, u64 epochSeconds) {
    if (titleId.empty()) return false;
    UserGamePref& pref = ensurePref(titleId);
    pref.lastPlayedEpoch = epochSeconds;
    ++pref.playCount;
    const std::string keyLower = toLowerAscii(titleId);
    const auto it = m_indexByTitleId.find(keyLower);
    if (it != m_indexByTitleId.end() && it->second < m_games.size()) {
        m_games[it->second].lastPlayedEpoch = pref.lastPlayedEpoch;
        m_games[it->second].playCount = pref.playCount;
    } else {
        for (auto& g : m_games) {
            if (g.titleId == titleId) {
                g.lastPlayedEpoch = pref.lastPlayedEpoch;
                g.playCount = pref.playCount;
            }
        }
    }
    ++m_revision;
    return true;
}

std::vector<std::size_t> GameLibrary::queryIndices(LibraryFilterMode filter,
                                                   GameRegion regionFilter,
                                                   const std::string& searchQuery,
                                                   LibrarySortMode sortMode) const {
    const std::string qLower = toLowerAscii(searchQuery);
    std::vector<std::size_t> result;
    result.reserve(m_games.size());

    for (std::size_t i = 0; i < m_games.size(); ++i) {
        const LibraryGame& g = m_games[i];
        if (filter == LibraryFilterMode::Favorites && !g.favorite) continue;
        if (filter == LibraryFilterMode::Recent && g.lastPlayedEpoch == 0 && g.playCount == 0) continue;
        if (regionFilter != GameRegion::All && g.region != regionFilter) continue;

        if (!qLower.empty()) {
            const std::string& tLower = g.titleLower;
            const std::string& idLower = g.titleIdLower;
            if (tLower.find(qLower) == std::string::npos &&
                idLower.find(qLower) == std::string::npos) {
                continue;
            }
        }
        result.push_back(i);
    }

    std::sort(result.begin(), result.end(), [&](std::size_t aIdx, std::size_t bIdx) {
        const LibraryGame& a = m_games[aIdx];
        const LibraryGame& b = m_games[bIdx];
        if (sortMode == LibrarySortMode::Recent) {
            if (a.lastPlayedEpoch != b.lastPlayedEpoch) {
                return a.lastPlayedEpoch > b.lastPlayedEpoch;
            }
        } else if (sortMode == LibrarySortMode::SizeDesc) {
            if (a.sizeBytes != b.sizeBytes) {
                return a.sizeBytes > b.sizeBytes;
            }
        }
        if (a.titleLower != b.titleLower) return a.titleLower < b.titleLower;
        return a.titleId < b.titleId;
    });

    return result;
}

Result GameLibrary::saveCache(const StorageEngine& storage, const char* path, ErrorLog* log) const {
    std::ostringstream oss;
    oss << "# NEXUS_LIBRARY_CACHE_V1\n";
    for (const auto& g : m_games) {
        oss << sanitizeTsvField(g.titleId) << '\t'
            << sanitizeTsvField(g.title) << '\t'
            << sanitizeTsvField(g.path) << '\t'
            << sanitizeTsvField(g.coverPath) << '\t'
            << static_cast<unsigned>(g.source) << '\t'
            << static_cast<unsigned>(g.region) << '\t'
            << static_cast<unsigned long long>(g.sizeBytes) << '\t'
            << (g.duplicateDetected ? 1 : 0) << '\t'
            << g.duplicateCount;
        if (!g.catalogTag.empty()) {
            oss << '\t' << sanitizeTsvField(g.catalogTag);
        }
        oss << '\n';
    }
    return storage.writeTextFileAtomic(path, oss.str(), false, log);
}

Result GameLibrary::loadCache(const StorageEngine& storage, const char* path, ErrorLog* log) {
    std::string raw;
    const Result r = storage.readTextFile(path, raw, StorageEngine::kMaxLibraryCacheBytes, log);
    if (!r.ok()) return r;

    m_games.clear();
    m_duplicatesMerged = 0;
    std::istringstream iss(raw);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty() || line[0] == '#') continue;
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
        if (cols.size() < 7 || cols[0].empty() || cols[2].empty()) continue;

        u32 rawSrc = 0;
        u32 rawReg = 0;
        u64 rawSize = 0;
        if (!parseStrictU32(cols[4], rawSrc) || rawSrc > static_cast<u32>(GameSource::MergedCatalog)) {
            rawSrc = static_cast<u32>(GameSource::Unknown);
        }
        if (!parseStrictU32(cols[5], rawReg) || rawReg > static_cast<u32>(GameRegion::Unknown)) {
            rawReg = static_cast<u32>(GameRegion::Unknown);
        }
        parseStrictU64(cols[6], rawSize);

        LibraryGame g;
        g.titleId = cols[0];
        g.title = cols[1].empty() ? cols[0] : cols[1];
        g.titleLower = toLowerAscii(g.title);
        g.titleIdLower = toLowerAscii(g.titleId);
        g.path = cols[2];
        g.coverPath = cols[3];
        g.source = static_cast<GameSource>(rawSrc);
        g.region = static_cast<GameRegion>(rawReg);
        g.sizeBytes = rawSize;
        if (cols.size() >= 10 && !cols[9].empty()) {
            g.catalogTag = cols[9];
            g.locationLabel = (g.source == GameSource::MergedCatalog)
                                  ? (std::string("Merged: ") + g.catalogTag)
                                  : sourceLocationLabel(g.source);
        } else {
            g.locationLabel = sourceLocationLabel(g.source);
        }
        if (cols.size() >= 9) {
            g.duplicateDetected = (cols[7] == "1");
            u32 dupCnt = 1;
            if (!parseStrictU32(cols[8], dupCnt) || dupCnt == 0) dupCnt = 1;
            g.duplicateCount = dupCnt;
        }
        m_games.push_back(std::move(g));
        if (m_games.size() >= kMaxTotalGames) break;
    }
    rebuildLookupMaps();
    applyUserPrefsToGames();
    ++m_revision;
    return Result::success();
}

Result GameLibrary::saveUserPrefs(const StorageEngine& storage, const char* path, ErrorLog* log) const {
    std::ostringstream oss;
    oss << "# NEXUS_LIBRARY_USER_PREFS_V1\n";
    for (const auto& p : m_prefs) {
        if (!p.favorite && p.lastPlayedEpoch == 0 && p.playCount == 0) continue;
        oss << sanitizeTsvField(p.titleId) << '\t'
            << (p.favorite ? 1 : 0) << '\t'
            << static_cast<unsigned long long>(p.lastPlayedEpoch) << '\t'
            << p.playCount << '\n';
    }
    return storage.writeTextFileAtomic(path, oss.str(), false, log);
}

Result GameLibrary::loadUserPrefs(const StorageEngine& storage, const char* path, ErrorLog* log) {
    std::string raw;
    const Result r = storage.readTextFile(path, raw, StorageEngine::kMaxConfigFileBytes, log);
    if (!r.ok()) return r;

    m_prefs.clear();
    std::istringstream iss(raw);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty() || line[0] == '#') continue;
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
        if (cols.size() < 4 || cols[0].empty()) continue;
        UserGamePref p;
        p.titleId = cols[0];
        p.favorite = (cols[1] == "1");
        parseStrictU64(cols[2], p.lastPlayedEpoch);
        parseStrictU32(cols[3], p.playCount);
        m_prefs.push_back(std::move(p));
    }
    applyUserPrefsToGames();
    return Result::success();
}

} // namespace nexus
