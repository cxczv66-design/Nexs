#include "game_library.hpp"
#include "param_sfo.hpp"
#include "../../source/compatibility/compat_layer.hpp"
#include "../../source/core/nexus_error.hpp"
#include "../../source/storage/storage_engine.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <sstream>
#include <sys/stat.h>

namespace nexus {

namespace {

bool parseStrictU64(const std::string& s, u64& out) noexcept {
    if (s.empty()) return false;
    for (unsigned char ch : s) {
        if (!std::isdigit(ch)) return false;
    }
    errno = 0;
    char* endPtr = nullptr;
    const unsigned long long val = std::strtoull(s.c_str(), &endPtr, 10);
    if (errno == ERANGE || !endPtr || *endPtr != '\0') return false;
    out = static_cast<u64>(val);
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

} // namespace

GameLibrary::GameLibrary() noexcept {
    m_scanRoots = {
        "/dev_hdd0/GAMES",
        "/dev_hdd0/GAMEZ",
        "/dev_hdd0/game",
        "/dev_hdd0/PS3ISO",
        "/dev_usb000/GAMES",
        "/dev_usb000/PS3ISO"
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
    if (p == "BLUS" || p == "BCUS" || p == "NPUB" || p == "NPUA") return GameRegion::Usa;
    if (p == "BLES" || p == "BCES" || p == "NPEB" || p == "NPEA") return GameRegion::Eur;
    if (p == "BLJM" || p == "BLJS" || p == "BCJS" || p == "BCJM" || p == "NPJB" || p == "NPJA") return GameRegion::Jpn;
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
        case GameSource::Hdd0Iso:     return "HDD0 / PS3ISO";
        case GameSource::Hdd0Folder:  return "HDD0 / GAMES";
        case GameSource::Hdd0NpDrm:   return "HDD0 / game";
        case GameSource::UsbFat32:    return "USB FAT32";
        case GameSource::OpticalBdvd: return "BDVD";
        case GameSource::RemoteStore: return "Remote";
        case GameSource::Unknown:
        default:                      return "Local";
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
        if ((c0 == 'B' || c0 == 'N') &&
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

void GameLibrary::beginScan(ErrorLog* log) {
    m_pending.clear();
    m_games.clear();
    m_scanProcessed = 0;
    m_scanTotal = 0;
    m_duplicatesMerged = 0;
    m_scanning = true;

    for (const std::string& root : m_scanRoots) {
        if (!isDirectory(root)) continue;
        DIR* dir = ::opendir(root.c_str());
        if (!dir) continue;

        std::size_t cap = 0;
        while (struct dirent* ent = ::readdir(dir)) {
            if (cap++ > 512) break;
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

    // Duplicate detection by Title ID (or normalized path)
    for (auto& existing : m_games) {
        if ((!game.titleId.empty() && existing.titleId == game.titleId) ||
            existing.path == game.path) {
            existing.duplicateDetected = true;
            ++existing.duplicateCount;
            ++m_duplicatesMerged;
            if (existing.coverPath.empty() && !game.coverPath.empty()) {
                existing.coverPath = game.coverPath;
            }
            if (existing.sizeBytes == 0 && game.sizeBytes > 0) {
                existing.sizeBytes = game.sizeBytes;
            }
            return;
        }
    }

    m_games.push_back(std::move(game));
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

UserGamePref& GameLibrary::ensurePref(const std::string& titleId) {
    for (auto& p : m_prefs) {
        if (p.titleId == titleId) return p;
    }
    m_prefs.push_back(UserGamePref{titleId, false, 0, 0});
    return m_prefs.back();
}

void GameLibrary::applyUserPrefsToGames() {
    for (auto& g : m_games) {
        for (const auto& p : m_prefs) {
            if (p.titleId == g.titleId) {
                g.favorite = p.favorite;
                g.lastPlayedEpoch = p.lastPlayedEpoch;
                g.playCount = p.playCount;
                break;
            }
        }
    }
}

bool GameLibrary::toggleFavorite(const std::string& titleId) {
    if (titleId.empty()) return false;
    UserGamePref& pref = ensurePref(titleId);
    pref.favorite = !pref.favorite;
    for (auto& g : m_games) {
        if (g.titleId == titleId) {
            g.favorite = pref.favorite;
        }
    }
    return pref.favorite;
}

bool GameLibrary::markPlayed(const std::string& titleId, u64 epochSeconds) {
    if (titleId.empty()) return false;
    UserGamePref& pref = ensurePref(titleId);
    pref.lastPlayedEpoch = epochSeconds;
    ++pref.playCount;
    for (auto& g : m_games) {
        if (g.titleId == titleId) {
            g.lastPlayedEpoch = pref.lastPlayedEpoch;
            g.playCount = pref.playCount;
        }
    }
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
            const std::string tLower = toLowerAscii(g.title);
            const std::string idLower = toLowerAscii(g.titleId);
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
        const std::string la = toLowerAscii(a.title);
        const std::string lb = toLowerAscii(b.title);
        if (la != lb) return la < lb;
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
            << g.duplicateCount << '\n';
    }
    return storage.writeTextFileAtomic(path, oss.str(), false, log);
}

Result GameLibrary::loadCache(const StorageEngine& storage, const char* path, ErrorLog* log) {
    std::string raw;
    const Result r = storage.readTextFile(path, raw, 1024u * 1024u, log);
    if (!r.ok()) return r;

    m_games.clear();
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
        if (!parseStrictU32(cols[4], rawSrc) || rawSrc > static_cast<u32>(GameSource::RemoteStore)) {
            rawSrc = static_cast<u32>(GameSource::Unknown);
        }
        if (!parseStrictU32(cols[5], rawReg) || rawReg > static_cast<u32>(GameRegion::Unknown)) {
            rawReg = static_cast<u32>(GameRegion::Unknown);
        }
        parseStrictU64(cols[6], rawSize);

        LibraryGame g;
        g.titleId = cols[0];
        g.title = cols[1].empty() ? cols[0] : cols[1];
        g.path = cols[2];
        g.coverPath = cols[3];
        g.source = static_cast<GameSource>(rawSrc);
        g.region = static_cast<GameRegion>(rawReg);
        g.sizeBytes = rawSize;
        g.locationLabel = sourceLocationLabel(g.source);
        if (cols.size() >= 9) {
            g.duplicateDetected = (cols[7] == "1");
            u32 dupCnt = 1;
            if (!parseStrictU32(cols[8], dupCnt) || dupCnt == 0) dupCnt = 1;
            g.duplicateCount = dupCnt;
        }
        m_games.push_back(std::move(g));
    }
    applyUserPrefsToGames();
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
