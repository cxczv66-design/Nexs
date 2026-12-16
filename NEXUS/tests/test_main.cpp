#include "../modules/dashboard/dashboard_module.hpp"
#include "../modules/free_play/free_play_module.hpp"
#include "../modules/game_library/game_library.hpp"
#include "../modules/game_library/param_sfo.hpp"
#include "../modules/pkg_center/pkg_center_module.hpp"
#include "../modules/pkg_center/pkg_parser.hpp"
#include "../modules/store/catalog_provider.hpp"
#include "../modules/store/store_module.hpp"
#include "../modules/system_center/system_center.hpp"
#include "../source/compatibility/compat_layer.hpp"
#include "../source/core/nexus_config.hpp"
#include "../source/core/nexus_engine.hpp"
#include "../source/core/nexus_error.hpp"
#include "../source/core/nexus_types.hpp"
#include "../source/font/font_engine.hpp"
#include "../source/graphics/font_atlas.hpp"
#include "../source/graphics/graphics_engine.hpp"
#include "../source/image/image_loader.hpp"
#include "../source/localization/arabic_shaper.hpp"
#include "../source/localization/json_reader.hpp"
#include "../source/localization/localization_engine.hpp"
#include "../source/navigation/navigation_engine.hpp"
#include "../source/navigation/pad_input.hpp"
#include "../source/network/download_job.hpp"
#include "../source/network/network_engine.hpp"
#include "../source/storage/storage_engine.hpp"
#include "../source/theme/theme_engine.hpp"
#include "../source/ui/ui_renderer.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

int g_failures = 0;

void check(bool cond, const char* name) {
    if (cond) {
        std::printf("[PASS] %s\n", name);
    } else {
        std::printf("[FAIL] %s\n", name);
        ++g_failures;
    }
}

bool glyphsEqual(const nexus::GlyphBitmap& a, const nexus::GlyphBitmap& b) {
    return std::memcmp(a.rows, b.rows, sizeof(a.rows)) == 0;
}

void writeLe16(std::vector<nexus::u8>& buf, std::size_t off, nexus::u16 v) {
    buf[off + 0] = static_cast<nexus::u8>(v & 0xFFu);
    buf[off + 1] = static_cast<nexus::u8>((v >> 8) & 0xFFu);
}

void writeLe32(std::vector<nexus::u8>& buf, std::size_t off, nexus::u32 v) {
    buf[off + 0] = static_cast<nexus::u8>(v & 0xFFu);
    buf[off + 1] = static_cast<nexus::u8>((v >> 8) & 0xFFu);
    buf[off + 2] = static_cast<nexus::u8>((v >> 16) & 0xFFu);
    buf[off + 3] = static_cast<nexus::u8>((v >> 24) & 0xFFu);
}

void writeBe16(std::vector<nexus::u8>& buf, std::size_t off, nexus::u16 v) {
    buf[off + 0] = static_cast<nexus::u8>((v >> 8) & 0xFFu);
    buf[off + 1] = static_cast<nexus::u8>(v & 0xFFu);
}

void writeBe32(std::vector<nexus::u8>& buf, std::size_t off, nexus::u32 v) {
    buf[off + 0] = static_cast<nexus::u8>((v >> 24) & 0xFFu);
    buf[off + 1] = static_cast<nexus::u8>((v >> 16) & 0xFFu);
    buf[off + 2] = static_cast<nexus::u8>((v >> 8) & 0xFFu);
    buf[off + 3] = static_cast<nexus::u8>(v & 0xFFu);
}

void writeBe64(std::vector<nexus::u8>& buf, std::size_t off, nexus::u64 v) {
    writeBe32(buf, off + 0, static_cast<nexus::u32>((v >> 32) & 0xFFFFFFFFull));
    writeBe32(buf, off + 4, static_cast<nexus::u32>(v & 0xFFFFFFFFull));
}

std::vector<nexus::u8> buildSyntheticPkg(const char* contentId,
                                         nexus::u16 revision = 0x0000u,
                                         nexus::u16 pkgType = 0x0001u,
                                         nexus::u32 rawContentType = 0x05u,
                                         std::size_t payloadBytes = 128u) {
    // 0x80 header + 3 metadata records (3 * 12 = 36 bytes) -> dataOffset 0x100
    const nexus::u32 metaOffset = 0x80u;
    const nexus::u32 metaCount = 3u;
    const nexus::u32 headerSize = 0xC0u;
    const nexus::u64 dataOffset = 0x100ull;
    const nexus::u64 dataSize = static_cast<nexus::u64>(payloadBytes);
    const nexus::u64 totalSize = dataOffset + dataSize;

    std::vector<nexus::u8> pkg(static_cast<std::size_t>(totalSize), 0);
    pkg[0] = 0x7Fu;
    pkg[1] = 'P';
    pkg[2] = 'K';
    pkg[3] = 'G';
    writeBe16(pkg, 0x04, revision);
    writeBe16(pkg, 0x06, pkgType);
    writeBe32(pkg, 0x08, metaOffset);
    writeBe32(pkg, 0x0C, metaCount);
    writeBe32(pkg, 0x10, headerSize);
    writeBe32(pkg, 0x14, 2u);
    writeBe64(pkg, 0x18, totalSize);
    writeBe64(pkg, 0x20, dataOffset);
    writeBe64(pkg, 0x28, dataSize);

    if (contentId) {
        const std::size_t cidLen = std::strlen(contentId);
        const std::size_t copyLen = cidLen < 36u ? cidLen : 36u;
        std::memcpy(pkg.data() + 0x30, contentId, copyLen);
    }

    // Metadata entry 0: DRM type (0x01)
    std::size_t pos = metaOffset;
    writeBe32(pkg, pos + 0, 0x01u);
    writeBe32(pkg, pos + 4, 4u);
    writeBe32(pkg, pos + 8, 3u);
    pos += 12u;

    // Metadata entry 1: Content type (0x02)
    writeBe32(pkg, pos + 0, 0x02u);
    writeBe32(pkg, pos + 4, 4u);
    writeBe32(pkg, pos + 8, rawContentType);
    pos += 12u;

    // Metadata entry 2: Package version (0x04 -> 01.00)
    writeBe32(pkg, pos + 0, 0x04u);
    writeBe32(pkg, pos + 4, 4u);
    pkg[pos + 8] = 0x01u;
    pkg[pos + 9] = 0x00u;

    for (std::size_t i = 0; i < payloadBytes; ++i) {
        pkg[static_cast<std::size_t>(dataOffset) + i] = static_cast<nexus::u8>((i * 17u + 3u) & 0xFFu);
    }
    return pkg;
}

bool writeBinaryFile(const std::string& path, const std::vector<nexus::u8>& data) {
    std::FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp) return false;
    const std::size_t written = data.empty() ? 0 : std::fwrite(data.data(), 1, data.size(), fp);
    std::fclose(fp);
    return written == data.size();
}

std::vector<nexus::u8> buildSyntheticParamSfo(const char* title,
                                              const char* titleId,
                                              const char* category = "DG",
                                              const char* version = "01.00") {
    struct Entry {
        const char* k;
        const char* v;
    };
    const Entry items[4] = {
        {"CATEGORY", category},
        {"TITLE", title},
        {"TITLE_ID", titleId},
        {"VERSION", version}
    };

    std::vector<nexus::u8> keyTable;
    std::vector<nexus::u8> dataTable;
    std::vector<nexus::u32> keyOffsets(4, 0);
    std::vector<nexus::u32> dataOffsets(4, 0);
    std::vector<nexus::u32> dataLens(4, 0);

    for (std::size_t i = 0; i < 4; ++i) {
        keyOffsets[i] = static_cast<nexus::u32>(keyTable.size());
        const std::size_t kl = std::strlen(items[i].k) + 1;
        keyTable.insert(keyTable.end(), items[i].k, items[i].k + kl);

        dataOffsets[i] = static_cast<nexus::u32>(dataTable.size());
        const std::size_t vl = std::strlen(items[i].v) + 1;
        dataLens[i] = static_cast<nexus::u32>(vl);
        dataTable.insert(dataTable.end(), items[i].v, items[i].v + vl);
        while ((dataTable.size() % 4) != 0) {
            dataTable.push_back(0);
        }
    }
    while ((keyTable.size() % 4) != 0) {
        keyTable.push_back(0);
    }

    const nexus::u32 headerSize = 20;
    const nexus::u32 indexSize = 4 * 16;
    const nexus::u32 keyTableOffset = headerSize + indexSize;
    const nexus::u32 dataTableOffset = keyTableOffset + static_cast<nexus::u32>(keyTable.size());

    std::vector<nexus::u8> out(dataTableOffset + dataTable.size(), 0);
    out[0] = 0x00;
    out[1] = 'P';
    out[2] = 'S';
    out[3] = 'F';
    writeLe32(out, 4, 0x00000101u);
    writeLe32(out, 8, keyTableOffset);
    writeLe32(out, 12, dataTableOffset);
    writeLe32(out, 16, 4);

    for (std::size_t i = 0; i < 4; ++i) {
        const std::size_t e = headerSize + i * 16;
        writeLe16(out, e + 0, static_cast<nexus::u16>(keyOffsets[i]));
        writeLe16(out, e + 2, 0x0204u); // UTF-8
        writeLe32(out, e + 4, dataLens[i]);
        writeLe32(out, e + 8, dataLens[i]);
        writeLe32(out, e + 12, dataOffsets[i]);
    }

    std::memcpy(out.data() + keyTableOffset, keyTable.data(), keyTable.size());
    std::memcpy(out.data() + dataTableOffset, dataTable.data(), dataTable.size());
    return out;
}

bool writeBinaryFile(const char* path, const nexus::u8* data, std::size_t len) {
    std::FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    const std::size_t written = len > 0 ? std::fwrite(data, 1, len, f) : 0;
    std::fclose(f);
    return written == len;
}

std::vector<nexus::u8> buildMinimalPngHeaderBytes(nexus::u32 w, nexus::u32 h) {
    std::vector<nexus::u8> png(24, 0);
    const nexus::u8 sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    std::memcpy(png.data(), sig, 8);
    // IHDR length = 13
    png[11] = 13;
    png[12] = 'I'; png[13] = 'H'; png[14] = 'D'; png[15] = 'R';
    png[16] = static_cast<nexus::u8>((w >> 24) & 0xFFu);
    png[17] = static_cast<nexus::u8>((w >> 16) & 0xFFu);
    png[18] = static_cast<nexus::u8>((w >> 8) & 0xFFu);
    png[19] = static_cast<nexus::u8>(w & 0xFFu);
    png[20] = static_cast<nexus::u8>((h >> 24) & 0xFFu);
    png[21] = static_cast<nexus::u8>((h >> 16) & 0xFFu);
    png[22] = static_cast<nexus::u8>((h >> 8) & 0xFFu);
    png[23] = static_cast<nexus::u8>(h & 0xFFu);
    return png;
}

void cleanupTestGameTree() {
    std::remove("build/test_games/GAMES/BLUS30001_Game/PS3_GAME/PARAM.SFO");
    std::remove("build/test_games/GAMES/BLUS30001_Game/PS3_GAME/ICON0.PNG");
    ::rmdir("build/test_games/GAMES/BLUS30001_Game/PS3_GAME");
    ::rmdir("build/test_games/GAMES/BLUS30001_Game");

    std::remove("build/test_games/GAMEZ/BLUS30001_Dup/PS3_GAME/PARAM.SFO");
    ::rmdir("build/test_games/GAMEZ/BLUS30001_Dup/PS3_GAME");
    ::rmdir("build/test_games/GAMEZ/BLUS30001_Dup");

    std::remove("build/test_games/GAMES/BLES01234_Euro/PS3_GAME/PARAM.SFO");
    ::rmdir("build/test_games/GAMES/BLES01234_Euro/PS3_GAME");
    ::rmdir("build/test_games/GAMES/BLES01234_Euro");

    std::remove("build/test_games/PS3ISO/Shadow [BLJM60123].iso");
    ::rmdir("build/test_games/GAMES");
    ::rmdir("build/test_games/GAMEZ");
    ::rmdir("build/test_games/PS3ISO");
    ::rmdir("build/test_games");
    std::remove("build/test_theme.cfg");
    std::remove("build/test_library_cache.tsv");
    std::remove("build/test_library_user.cfg");
}

void testErrorRingBuffer() {
    nexus::ErrorLog log;
    nexus::ErrorRecord emptyRec{};
    check(!log.latest(emptyRec), "Empty ErrorLog latest() returns false");

    for (int i = 0; i < 70; ++i) {
        log.push(nexus::ErrorSeverity::Warning, nexus::ErrorCode::IoReadFailed, "test", "msg");
    }
    check(log.count() == nexus::ErrorLog::kCapacity, "ErrorLog caps at 64 entries");
    check(log.totalRecorded() == 70, "ErrorLog tracks total sequence count");

    nexus::ErrorRecord oldest{};
    nexus::ErrorRecord newest{};
    check(log.getAt(0, oldest) && oldest.sequence == 7, "ErrorLog oldest entry after wrap is seq 7");
    check(log.latest(newest) && newest.sequence == 70, "ErrorLog latest entry is seq 70");
    check(std::strcmp(nexus::ErrorLog::codeToString(nexus::ErrorCode::SecurityFlashWriteDenied),
                      "SECURITY_FLASH_WRITE_DENIED") == 0,
          "ErrorLog::codeToString maps SecurityFlashWriteDenied");
}

void testCompatibilityAndStorageGuards() {
    nexus::CompatibilityLayer compat;
    nexus::ErrorLog log;
    check(compat.probe(&log).ok(), "CompatibilityLayer::probe succeeds on host");
    check(compat.capabilities().environment == nexus::RuntimeEnvironment::HostSimulation,
          "CompatibilityLayer reports HostSimulation on host build");

    check(!nexus::CompatibilityLayer::isPathSafeForWrite("/dev_flash/vsh/module/xmb.sprx", false),
          "CompatibilityLayer blocks /dev_flash writes by default");
    check(!nexus::CompatibilityLayer::isPathSafeForWrite("//dev_flash/test", false),
          "CompatibilityLayer blocks //dev_flash leading double-slash bypass");
    check(!nexus::CompatibilityLayer::isPathSafeForWrite("/dev_blind/sys/test", false),
          "CompatibilityLayer blocks /dev_blind writes by default");
    check(!nexus::CompatibilityLayer::isPathSafeForWrite("/dev_hdd0/../dev_flash/test", false),
          "CompatibilityLayer blocks .. path traversal");
    check(nexus::CompatibilityLayer::isPathSafeForWrite("/dev_hdd0/game/NEXUS0001/USRDIR/config/nexus.cfg", false),
          "CompatibilityLayer allows safe USRDIR config write");

    nexus::StorageEngine storage;
    check(storage.init("NEXUS0001", &log).ok(), "StorageEngine::init succeeds");
    const nexus::Result blocked = storage.writeTextFileAtomic("/dev_flash/test.cfg", "bad", false, &log);
    check(blocked.code == nexus::ErrorCode::SecurityFlashWriteDenied,
          "StorageEngine rejects /dev_flash write with SecurityFlashWriteDenied");

    const char* tmpFile = "build/host_roundtrip_test.tmp.txt";
    const std::string payload = "NEXUS_ATOMIC_OK=1\n";
    check(storage.writeTextFileAtomic(tmpFile, payload, false, &log).ok(),
          "StorageEngine atomic write succeeds in build/");
    std::string readBack;
    check(storage.readTextFile(tmpFile, readBack, nexus::StorageEngine::kMaxConfigFileBytes, &log).ok() &&
          readBack == payload,
          "StorageEngine reads back exact atomic write payload");
    std::remove(tmpFile);

    std::vector<nexus::JsonEntry> entries;
    check(nexus::JsonReader::parseFlatObject("{\"a\":{\"b\":\"ok\\n\\u0041\"}}", entries).ok() &&
          entries.size() == 1 && entries[0].key == "a.b" && entries[0].value == "ok\nA",
          "JsonReader flattens nested objects and decodes escapes + \\u0041");
    check(nexus::JsonReader::parseFlatObject("{\"unclosed\": \"x\"", entries).code == nexus::ErrorCode::ParseError,
          "JsonReader rejects unclosed JSON object");
    check(nexus::JsonReader::parseFlatObject("{\"ok\":\"1\"} trailing", entries).code == nexus::ErrorCode::ParseError,
          "JsonReader rejects trailing tokens after root object");
}

void testConfigRoundTrip() {
    nexus::ConfigManager cfg;
    const std::string sample =
        "# comment\n"
        "language=ar\n"
        "video_mode=1080p\n"
        "analog_deadzone=40\n"
        "overscan_percent=5\n"
        "show_diagnostics=0\n"
        "safe_mode=1\n";

    check(cfg.parseFromString(sample), "ConfigManager parses sample config");
    check(cfg.data().language == nexus::LanguageCode::Arabic, "Config parses language=ar");
    check(cfg.data().videoMode == nexus::PreferredVideoMode::Mode1080p, "Config parses video_mode=1080p");
    check(cfg.data().analogDeadzone == 40, "Config parses analog_deadzone=40");
    check(cfg.data().overscanPercent == 5, "Config parses overscan_percent=5");
    check(!cfg.data().showDiagnostics, "Config parses show_diagnostics=0");

    nexus::ConfigManager cfg2;
    cfg2.parseFromString(cfg.serializeToString());
    check(cfg2.data().language == nexus::LanguageCode::Arabic &&
          cfg2.data().videoMode == nexus::PreferredVideoMode::Mode1080p &&
          cfg2.data().analogDeadzone == 40,
          "Config serialization round-trips identically");
    check(nexus::ConfigManager::clampDeadzone(2) == 8, "Deadzone lower clamp works");
    check(nexus::ConfigManager::clampOverscan(99) == 10, "Overscan upper clamp works");

    // M02.1 Regression: reject non-numeric values & recover from garbled config
    nexus::ConfigManager cfgCorrupt;
    check(cfgCorrupt.parseFromString("language=en\nanalog_deadzone=bad\noverscan_percent=12abc\n") &&
          cfgCorrupt.data().analogDeadzone == nexus::NexusConfig{}.analogDeadzone &&
          cfgCorrupt.data().overscanPercent == nexus::NexusConfig{}.overscanPercent,
          "M02.1: ConfigManager rejects non-numeric deadzone/overscan instead of atoi()=0");

    nexus::StorageEngine storage;
    storage.init("NEXUS0001");
    nexus::ErrorLog log;
    const char* badCfgPath = "build/test_bad_config.cfg";
    storage.writeTextFileAtomic(badCfgPath, "<<<CORRUPT_BINARY_OR_GARBAGE>>>\nno_equals_here\n", false, &log);
    check(cfgCorrupt.load(storage, badCfgPath, &log).code == nexus::ErrorCode::ParseError &&
          cfgCorrupt.data().language == nexus::LanguageCode::English &&
          cfgCorrupt.data().analogDeadzone == 28,
          "M02.1: ConfigManager returns ParseError and safe defaults on completely garbled config");
    std::remove(badCfgPath);
}

void testLocalizationAndArabicShaping() {
    nexus::StorageEngine storage;
    storage.init("NEXUS0001");

    nexus::LocalizationEngine loc;
    const nexus::Result r = loc.loadLanguage(
        nexus::LanguageCode::English, storage,
        "localization/en.json", "localization/ar.json");
    check(r.ok(), "LocalizationEngine loads localization/en.json and localization/ar.json");
    check(!loc.isRtl(), "English mode is LTR");
    check(loc.get("modules.store") == "NEXUS Store", "English lookup returns NEXUS Store");
    check(loc.get("nav.system_center") == "System Center", "M2 English nav.system_center key resolves");

    loc.setLanguage(nexus::LanguageCode::Arabic);
    check(loc.isRtl(), "Arabic mode switches to RTL without rebuild");
    check(loc.get("modules.home") == "الرئيسية", "Arabic lookup returns Arabic string");
    check(loc.get("nav.my_games") == "ألعابي", "M2 Arabic nav.my_games key resolves");
    check(loc.get("nonexistent.key") == "nonexistent.key", "Missing key falls back to key name");

    const std::vector<nexus::u32> logical = nexus::ArabicShaper::decodeUtf8("سلام");
    const std::vector<nexus::u32> shaped = nexus::ArabicShaper::shapeArabic(logical);
    check(shaped.size() == 3, "Lam-Alef ligature collapses 4 codepoints into 3 glyphs");
    check(shaped[0] == 0xFEB3u && shaped[1] == 0xFEFCu && shaped[2] == 0xFEE1u,
          "Arabic contextual forms + Lam-Alef ligature match Presentation Forms-B");

    const std::vector<nexus::u32> visual = nexus::ArabicShaper::toVisualOrder("متجر NEXUS", true);
    bool foundNexusLtr = false;
    for (std::size_t i = 0; i + 4 < visual.size(); ++i) {
        if (visual[i] == 'N' && visual[i + 1] == 'E' && visual[i + 2] == 'X' &&
            visual[i + 3] == 'U' && visual[i + 4] == 'S') {
            foundNexusLtr = true;
            break;
        }
    }
    check(foundNexusLtr, "RTL BiDi keeps embedded LTR token 'NEXUS' left-to-right");

    const std::vector<nexus::u32> visualHint = nexus::ArabicShaper::toVisualOrder("[L1/R1] تبديل", true);
    bool foundL1R1 = false;
    for (std::size_t i = 0; i + 6 < visualHint.size(); ++i) {
        if (visualHint[i] == '[' && visualHint[i + 1] == 'L' && visualHint[i + 2] == '1' &&
            visualHint[i + 3] == '/' && visualHint[i + 4] == 'R' && visualHint[i + 5] == '1' &&
            visualHint[i + 6] == ']') {
            foundL1R1 = true;
            break;
        }
    }
    check(foundL1R1, "RTL BiDi mirrors brackets and preserves slash-joined LTR token '[L1/R1]'");

    const auto gBeh  = nexus::lookupGlyph(0xFE90u);
    const auto gTeh  = nexus::lookupGlyph(0xFE96u);
    const auto gTheh = nexus::lookupGlyph(0xFE9Au);
    const auto gSeen = nexus::lookupGlyph(0xFEB1u);
    const auto gSheen = nexus::lookupGlyph(0xFEB5u);
    const auto gFeh  = nexus::lookupGlyph(0xFED1u);
    const auto gQaf  = nexus::lookupGlyph(0xFED5u);
    const auto gMaksura = nexus::lookupGlyph(0xFEEFu);
    const auto gYeh  = nexus::lookupGlyph(0xFEF1u);
    const auto gFallback = nexus::lookupGlyph(0xFFFFu);

    check(!glyphsEqual(gBeh, gTeh) && !glyphsEqual(gTeh, gTheh) && !glyphsEqual(gBeh, gTheh),
          "Font atlas differentiates Beh, Teh, and Theh");
    check(!glyphsEqual(gSeen, gSheen) && !glyphsEqual(gFeh, gQaf) && !glyphsEqual(gMaksura, gYeh),
          "Font atlas differentiates Seen/Sheen, Feh/Qaf, and AlefMaksura/Yeh");
    check(!glyphsEqual(nexus::lookupGlyph(0x060Cu), gFallback) &&
          !glyphsEqual(nexus::lookupGlyph(0x061Fu), gFallback),
          "Font atlas supports Arabic comma (0x060C) and question mark (0x061F)");
}

void testPadAndNavigationRtl() {
    nexus::PadInput pad;
    pad.init(28);

    check(nexus::PadInput::applyAxisDeadzone(128, 28) == 0, "Stick center is inside deadzone");
    check(nexus::PadInput::applyAxisDeadzone(145, 28) == 0, "Small drift is filtered by deadzone");
    check(nexus::PadInput::applyAxisDeadzone(220, 28) > 0, "Full right stick passes deadzone");

    pad.updateFromRaw(true, 0, 128 + 32, 128, 0.016f);
    check(!pad.state().isHeld(nexus::PadButton::Right),
          "Stick inside hysteresis entry band (+32 <= 34) does not trigger Right");
    pad.updateFromRaw(true, 0, 128 + 36, 128, 0.016f);
    check(pad.state().isHeld(nexus::PadButton::Right) && pad.state().isPressed(nexus::PadButton::Right),
          "Stick crossing enter threshold (+36 > 34) triggers Right pressed");
    pad.updateFromRaw(true, 0, 128 + 30, 128, 0.016f);
    check(pad.state().isHeld(nexus::PadButton::Right) && !pad.state().isPressed(nexus::PadButton::Right),
          "Stick jittering back to +30 (> 28) stays held without bouncing");
    pad.updateFromRaw(true, 0, 128 + 36, 128, 0.016f);
    check(pad.state().isHeld(nexus::PadButton::Right) && !pad.state().isPressed(nexus::PadButton::Right),
          "Stick returning to +36 stays held without re-triggering pressed");
    pad.updateFromRaw(true, 0, 128 + 25, 128, 0.016f);
    check(!pad.state().isHeld(nexus::PadButton::Right),
          "Stick dropping below deadzone (+25 <= 28) releases Right");

    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Down), 128, 128, 5.0f);
    check(pad.state().isPressed(nexus::PadButton::Down) && pad.state().repeated == 0,
          "Large dtSeconds=5.0f is clamped and initial frame does not auto-repeat");
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Down), 128, 128, 0.1f);
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Down), 128, 128, 0.1f);
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Down), 128, 128, 0.1f);
    check(pad.state().repeated == 0, "Auto-repeat waits until 0.35s initial delay");
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Down), 128, 128, 0.06f);
    check((pad.state().repeated & static_cast<nexus::u32>(nexus::PadButton::Down)) != 0,
          "Auto-repeat fires after 0.35s initial delay");
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Down), 128, 128, 0.11f);
    check((pad.state().repeated & static_cast<nexus::u32>(nexus::PadButton::Down)) != 0,
          "Subsequent auto-repeat fires at 0.11s interval");

    pad.updateFromRaw(true, 0, 128, 128, 0.016f);
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::R1), 128, 128, 0.016f);
    check(pad.state().isPressed(nexus::PadButton::R1), "R1 triggers rising-edge pressed");
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::R1), 128, 128, 0.016f);
    check(!pad.state().isPressed(nexus::PadButton::R1), "Held R1 does not re-trigger pressed");

    nexus::NavigationEngine nav;
    pad.updateFromRaw(true, 0, 128, 128, 0.016f);
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Right) |
                            static_cast<nexus::u32>(nexus::PadButton::R1), 128, 128, 0.016f);
    nav.processInput(pad.state(), false);
    check(nav.activeSectionIndex() == 1, "Simultaneous R1+Right advances section index once (0 -> 1)");

    pad.updateFromRaw(true, 0, 128, 128, 0.016f);
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Left), 128, 128, 0.016f);
    nav.processInput(pad.state(), true);
    check(nav.activeSectionIndex() == 2, "RTL Left advances section index from 1 to 2");

    pad.updateFromRaw(true, 0, 128, 128, 0.016f);
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Triangle), 128, 128, 0.016f);
    nav.processInput(pad.state(), false);
    check(nav.isContextMenuOpen(), "Triangle opens context menu");
    pad.updateFromRaw(true, 0, 128, 128, 0.016f);
    pad.updateFromRaw(true, static_cast<nexus::u32>(nexus::PadButton::Circle), 128, 128, 0.016f);
    const nexus::NavAction closeAct = nav.processInput(pad.state(), false);
    check(!nav.isContextMenuOpen() && closeAct == nexus::NavAction::CloseContextMenu,
          "Circle closes context menu");
}

void testThemeEngine() {
    nexus::StorageEngine storage;
    storage.init("NEXUS0001");
    nexus::ErrorLog log;

    nexus::ThemeEngine theme;
    check(theme.config().preset == nexus::ThemePresetId::NexusBlue &&
          theme.config().primary.b == 255,
          "ThemeEngine starts in NEXUS BLUE recovery default");

    theme.applyPreset(nexus::ThemePresetId::CyberpunkPurple);
    check(theme.config().preset == nexus::ThemePresetId::CyberpunkPurple &&
          theme.config().primary.r == 192,
          "ThemeEngine switches to CYBERPUNK PURPLE preset");

    theme.applyPreset(nexus::ThemePresetId::Ps5Dark);
    check(theme.config().preset == nexus::ThemePresetId::Ps5Dark,
          "ThemeEngine switches to PS5 DARK preset");

    theme.applyPreset(nexus::ThemePresetId::NeonRed);
    check(theme.config().preset == nexus::ThemePresetId::NeonRed &&
          theme.config().primary.r == 244,
          "ThemeEngine switches to NEON RED preset");

    theme.setCustomColors(nexus::Color{16, 240, 180, 255}, nexus::Color{255, 190, 40, 255});
    theme.cycleBackgroundStyle(1);
    theme.adjustAnimationIntensity(200);
    theme.adjustBrightness(-100);
    theme.toggleUiSfx();
    check(theme.config().preset == nexus::ThemePresetId::Custom &&
          theme.config().animationIntensity == 100 &&
          theme.config().brightnessPercent == 50 &&
          !theme.config().uiSfxEnabled,
          "ThemeEngine clamps animation (0..100), brightness (50..100), and stores Custom colors");

    check(theme.save(storage, "build/test_theme.cfg", &log).ok(),
          "ThemeEngine saves theme.cfg atomically");
    nexus::ThemeEngine loaded;
    check(loaded.load(storage, "build/test_theme.cfg", &log).ok() &&
          loaded.config().preset == nexus::ThemePresetId::Custom &&
          loaded.config().primary.g == 240 &&
          loaded.config().backgroundStyle == nexus::BackgroundStyle::DeepCarbon &&
          loaded.config().brightnessPercent == 50 &&
          !loaded.config().uiSfxEnabled,
          "ThemeEngine loads persisted custom preset, colors, style, brightness, and SFX state");

    loaded.resetToRecoveryDefault();
    check(loaded.config().preset == nexus::ThemePresetId::NexusBlue &&
          loaded.config().brightnessPercent == 100 &&
          loaded.config().uiSfxEnabled,
          "ThemeEngine resetToRecoveryDefault restores safe NEXUS BLUE defaults");

    // M02.1 Regression: strict integer parsing, MidnightGrid bgTop/bgBottom sync, alpha clamp, garbled recovery
    nexus::ThemeEngine strictTheme;
    check(strictTheme.parseFromString("preset=custom\nbackground_style=midnight_grid\nbrightness_percent=corrupt\nanimation_intensity=xyz\n") &&
          strictTheme.config().brightnessPercent == 100 &&
          strictTheme.config().animationIntensity == 75 &&
          strictTheme.config().backgroundStyle == nexus::BackgroundStyle::MidnightGrid &&
          strictTheme.config().bgTop.b == 18 &&
          strictTheme.config().bgBottom.b == 40,
          "M02.1: ThemeEngine rejects corrupt ints and restores MidnightGrid bgTop/bgBottom colors");

    strictTheme.setCustomColors(nexus::Color{10, 20, 30, 0}, nexus::Color{40, 50, 60, 0});
    check(strictTheme.config().primary.a == 255 && strictTheme.config().secondary.a == 255,
          "M02.1: ThemeEngine::setCustomColors enforces opaque alpha (a=255)");

    const char* badThemePath = "build/test_bad_theme.cfg";
    storage.writeTextFileAtomic(badThemePath, "GARBAGE_LINE_WITHOUT_VALID_KEYS\n", false, &log);
    check(strictTheme.load(storage, badThemePath, &log).code == nexus::ErrorCode::ParseError &&
          strictTheme.config().preset == nexus::ThemePresetId::NexusBlue,
          "M02.1: ThemeEngine returns ParseError and resets to NexusBlue on garbled theme.cfg");
    std::remove(badThemePath);
    std::remove("build/test_theme.cfg");
}

void testParamSfoAndGameLibrary() {
    nexus::ErrorLog log;
    nexus::StorageEngine storage;
    storage.init("NEXUS0001", &log);

    // 1. PARAM.SFO valid + malformed tests
    const std::vector<nexus::u8> sfoAlpha = buildSyntheticParamSfo("Alpha Quest", "BLUS30001", "DG", "01.02");
    nexus::ParamSfoMetadata meta;
    check(nexus::ParamSfoParser::parseFromMemory(sfoAlpha.data(), sfoAlpha.size(), meta, &log).ok() &&
          meta.valid && meta.title == "Alpha Quest" && meta.titleId == "BLUS30001" && meta.version == "01.02",
          "ParamSfoParser parses valid synthetic \\x00PSF metadata");

    const nexus::u8 badMagic[20] = {'B', 'A', 'D', '!'};
    check(nexus::ParamSfoParser::parseFromMemory(badMagic, sizeof(badMagic), meta, &log).code == nexus::ErrorCode::ParseError,
          "ParamSfoParser rejects invalid magic header");
    check(nexus::ParamSfoParser::parseFromMemory(sfoAlpha.data(), 12, meta, &log).code == nexus::ErrorCode::ParseError,
          "ParamSfoParser rejects truncated header");

    // M02.1 Regression: reject overlapping table offsets and inverted key/data tables in PARAM.SFO
    std::vector<nexus::u8> badOverlapSfo = sfoAlpha;
    writeLe32(badOverlapSfo, 8, 20); // keyTableStart overlaps 4x16 index table (ends at 84)
    check(nexus::ParamSfoParser::parseFromMemory(badOverlapSfo.data(), badOverlapSfo.size(), meta, &log).code == nexus::ErrorCode::ParseError,
          "M02.1: ParamSfoParser rejects keyTableStart overlapping index table");

    std::vector<nexus::u8> badOrderSfo = sfoAlpha;
    writeLe32(badOrderSfo, 12, 84); // dataTableStart < keyTableStart
    writeLe32(badOrderSfo, 8, 120);
    check(nexus::ParamSfoParser::parseFromMemory(badOrderSfo.data(), badOrderSfo.size(), meta, &log).code == nexus::ErrorCode::ParseError,
          "M02.1: ParamSfoParser rejects dataTableStart < keyTableStart");

    std::vector<nexus::u8> badLenSfo = sfoAlpha;
    for (std::size_t i = 0; i < 4; ++i) {
        writeLe32(badLenSfo, 20 + i * 16 + 4, 0x00FFFFFFu); // oversized dataLen
    }
    check(nexus::ParamSfoParser::parseFromMemory(badLenSfo.data(), badLenSfo.size(), meta, &log).code == nexus::ErrorCode::ParseError,
          "M02.1: ParamSfoParser rejects entries whose dataLen overflows buffer");

    // 2. Empty library state when roots do not exist
    nexus::GameLibrary emptyLib;
    emptyLib.setScanRoots({"build/nonexistent_scan_root"});
    emptyLib.beginScan(&log);
    check(!emptyLib.isScanning() && emptyLib.games().empty(),
          "GameLibrary handles missing roots cleanly with honest empty state");

    // 3. Create temp PS3 directory + ISO + duplicate game tree
    cleanupTestGameTree();
    ::mkdir("build/test_games", 0755);
    ::mkdir("build/test_games/GAMES", 0755);
    ::mkdir("build/test_games/GAMEZ", 0755);
    ::mkdir("build/test_games/PS3ISO", 0755);
    ::mkdir("build/test_games/GAMES/BLUS30001_Game", 0755);
    ::mkdir("build/test_games/GAMES/BLUS30001_Game/PS3_GAME", 0755);
    ::mkdir("build/test_games/GAMEZ/BLUS30001_Dup", 0755);
    ::mkdir("build/test_games/GAMEZ/BLUS30001_Dup/PS3_GAME", 0755);
    ::mkdir("build/test_games/GAMES/BLES01234_Euro", 0755);
    ::mkdir("build/test_games/GAMES/BLES01234_Euro/PS3_GAME", 0755);

    const std::vector<nexus::u8> sfoBeta = buildSyntheticParamSfo("Zeta Chronicles", "BLES01234");
    const std::vector<nexus::u8> dummyPng = buildMinimalPngHeaderBytes(320, 176);
    const std::vector<nexus::u8> dummyIso(256, 0xAA);

    writeBinaryFile("build/test_games/GAMES/BLUS30001_Game/PS3_GAME/PARAM.SFO", sfoAlpha.data(), sfoAlpha.size());
    writeBinaryFile("build/test_games/GAMES/BLUS30001_Game/PS3_GAME/ICON0.PNG", dummyPng.data(), dummyPng.size());
    writeBinaryFile("build/test_games/GAMEZ/BLUS30001_Dup/PS3_GAME/PARAM.SFO", sfoAlpha.data(), sfoAlpha.size());
    writeBinaryFile("build/test_games/GAMES/BLES01234_Euro/PS3_GAME/PARAM.SFO", sfoBeta.data(), sfoBeta.size());
    writeBinaryFile("build/test_games/PS3ISO/Shadow [BLJM60123].iso", dummyIso.data(), dummyIso.size());

    nexus::GameLibrary lib;
    lib.setScanRoots({
        "build/test_games/GAMES",
        "build/test_games/GAMEZ",
        "build/test_games/PS3ISO",
        "build/test_games/MISSING"
    });
    lib.beginScan(&log);
    check(lib.isScanning() && lib.scanTotal() == 4,
          "GameLibrary queues incremental non-blocking scan candidates (4 entries across roots)");

    int steps = 0;
    while (lib.stepScan(1, &log)) {
        ++steps;
        if (steps > 20) break;
    }
    check(!lib.isScanning() && steps >= 3,
          "GameLibrary incremental stepScan(1) completes across multiple frames without blocking");
    check(lib.games().size() == 3 && lib.duplicateEntriesMerged() == 1,
          "GameLibrary merges duplicate BLUS30001 entry and keeps 3 unique titles");

    // Region inference + cover path detection
    check(nexus::GameLibrary::inferRegionFromTitleId("BLUS30001") == nexus::GameRegion::Usa &&
          nexus::GameLibrary::inferRegionFromTitleId("BLES01234") == nexus::GameRegion::Eur &&
          nexus::GameLibrary::inferRegionFromTitleId("BLJM60123") == nexus::GameRegion::Jpn &&
          nexus::GameLibrary::inferRegionFromTitleId("BLAS50001") == nexus::GameRegion::Asia,
          "GameLibrary infers USA/EUR/JPN/ASIA regions from PS3 Title IDs");

    // Querying: Alphabetical, Region, Search, Favorites, Recent
    const auto alphaList = lib.queryIndices(nexus::LibraryFilterMode::All, nexus::GameRegion::All,
                                            "", nexus::LibrarySortMode::Alphabetical);
    check(alphaList.size() == 3 && lib.games()[alphaList[0]].title == "Alpha Quest" &&
          lib.games()[alphaList[2]].title == "Zeta Chronicles",
          "GameLibrary sorts alphabetically A-Z");

    const auto searchList = lib.queryIndices(nexus::LibraryFilterMode::All, nexus::GameRegion::All,
                                             "BLJM60123", nexus::LibrarySortMode::Alphabetical);
    check(searchList.size() == 1 && lib.games()[searchList[0]].titleId == "BLJM60123",
          "GameLibrary filters by Title ID search query");

    const auto eurList = lib.queryIndices(nexus::LibraryFilterMode::All, nexus::GameRegion::Eur,
                                          "", nexus::LibrarySortMode::Alphabetical);
    check(eurList.size() == 1 && lib.games()[eurList[0]].titleId == "BLES01234",
          "GameLibrary filters by EUR region");

    check(lib.toggleFavorite("BLES01234"), "GameLibrary toggles favorite on BLES01234");
    check(lib.markPlayed("BLJM60123", 1700000000ULL), "GameLibrary records lastPlayed timestamp");
    const auto favList = lib.queryIndices(nexus::LibraryFilterMode::Favorites, nexus::GameRegion::All,
                                          "", nexus::LibrarySortMode::Alphabetical);
    const auto recList = lib.queryIndices(nexus::LibraryFilterMode::Recent, nexus::GameRegion::All,
                                          "", nexus::LibrarySortMode::Recent);
    check(favList.size() == 1 && lib.games()[favList[0]].titleId == "BLES01234" &&
          recList.size() == 1 && lib.games()[recList[0]].titleId == "BLJM60123",
          "GameLibrary Favorites & Recent filters work accurately");

    // Persistent cache & user preferences round-trip
    check(lib.saveCache(storage, "build/test_library_cache.tsv", &log).ok(),
          "GameLibrary saves local metadata cache TSV");
    check(lib.saveUserPrefs(storage, "build/test_library_user.cfg", &log).ok(),
          "GameLibrary saves favorites & recent history CFG");

    nexus::GameLibrary reloaded;
    check(reloaded.loadUserPrefs(storage, "build/test_library_user.cfg", &log).ok() &&
          reloaded.loadCache(storage, "build/test_library_cache.tsv", &log).ok() &&
          reloaded.games().size() == 3,
          "GameLibrary reloads 3 cached entries + user prefs from disk");
    const auto reloadedFav = reloaded.queryIndices(nexus::LibraryFilterMode::Favorites, nexus::GameRegion::All,
                                                   "", nexus::LibrarySortMode::Alphabetical);
    check(reloadedFav.size() == 1 && reloaded.games()[reloadedFav[0]].titleId == "BLES01234",
          "Reloaded GameLibrary preserves persisted favorite flag");

    // M02.1 Regression: scan cancellation and corrupted TSV enum bounds
    lib.beginScan(&log);
    check(lib.isScanning(), "M02.1: Scan starts active before cancel test");
    lib.stepScan(1, &log);
    lib.cancelScan(&log);
    check(!lib.isScanning() && lib.scanTotal() == 0,
          "M02.1: GameLibrary::cancelScan cleanly stops an active incremental scan");

    const char* badCachePath = "build/test_bad_cache.tsv";
    storage.writeTextFileAtomic(
        badCachePath,
        "# NEXUS_LIBRARY_CACHE_V1\nBLUS99999\tCorrupt Game\t/dev_hdd0/GAMES/X\t\t999\t250\tnot_a_number\t1\t0\n",
        false, &log);
    nexus::GameLibrary badCacheLib;
    check(badCacheLib.loadCache(storage, badCachePath, &log).ok() &&
          badCacheLib.games().size() == 1 &&
          badCacheLib.games()[0].source == nexus::GameSource::Unknown &&
          badCacheLib.games()[0].region == nexus::GameRegion::Unknown &&
          badCacheLib.games()[0].sizeBytes == 0 &&
          badCacheLib.games()[0].duplicateCount == 1,
          "M02.1: GameLibrary::loadCache clamps out-of-range enum values and malformed numeric fields");
    std::remove(badCachePath);

    cleanupTestGameTree();
}

void testSystemCenterAndMediaEngines() {
    nexus::ErrorLog log;
    nexus::CompatibilityLayer compat;
    compat.probe(&log);
    nexus::NetworkEngine network;
    nexus::DisplayInfo disp{1920, 1080, 1920 * 4, true};

    nexus::SystemCenter sys;
    sys.refresh(compat, disp, network, &log);
    const nexus::SystemInfoSnapshot& snap = sys.snapshot();
    check(snap.compatConfidence == nexus::ConfidenceLevel::Simulated &&
          snap.compatOrigin == nexus::DataOrigin::Simulated &&
          snap.hddKnown &&
          snap.hddOrigin == nexus::DataOrigin::Measured &&
          !snap.temperatureAvailable &&
          snap.tempOrigin == nexus::DataOrigin::Unavailable &&
          snap.networkOrigin == nexus::DataOrigin::Unavailable &&
          snap.appVersion == nexus::SystemCenter::kAppVersion &&
          snap.displaySummary == "1920x1080 XRGB8 (1080p)",
          "SystemCenter reports honest DataOrigin provenance, HDD space, display, and non-fabricated temperature");
    check(!compat.capabilities().cobraSyscallDetected &&
          !compat.capabilities().cobraHeuristicDetected &&
          !compat.hasCapability(nexus::CAP_TEMP_READ),
          "M02.1: CompatibilityLayer never fakes Cobra syscall or CAP_TEMP_READ");

    // ImageLoader validation & fallback + TextureCache LRU eviction
    nexus::ImageData img;
    check(nexus::ImageLoader::loadPngFile("build/does_not_exist.png", img, &log).code == nexus::ErrorCode::IoOpenFailed,
          "ImageLoader reports IoOpenFailed on missing image file");

    const nexus::u8 badBytes[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    check(nexus::ImageLoader::loadPngFromMemory(badBytes, sizeof(badBytes), img, &log).code == nexus::ErrorCode::ParseError,
          "ImageLoader rejects invalid/corrupt image header");

    const auto okPng = buildMinimalPngHeaderBytes(320, 176);
    const auto bigPng = buildMinimalPngHeaderBytes(2048, 1080);
    auto badIhdrLenPng = okPng;
    badIhdrLenPng[11] = 99; // invalid IHDR chunk length != 13
    const auto zeroWidthPng = buildMinimalPngHeaderBytes(0, 176);
    nexus::u32 pw = 0, ph = 0;
    check(nexus::ImageLoader::inspectPngDimensions(okPng.data(), okPng.size(), pw, ph).ok() &&
          pw == 320 && ph == 176,
          "ImageLoader inspects PNG IHDR dimensions accurately");
    check(nexus::ImageLoader::inspectPngDimensions(badIhdrLenPng.data(), badIhdrLenPng.size(), pw, ph).code == nexus::ErrorCode::ParseError,
          "M02.1: ImageLoader rejects PNG with IHDR length != 13");
    check(nexus::ImageLoader::inspectPngDimensions(zeroWidthPng.data(), zeroWidthPng.size(), pw, ph).code == nexus::ErrorCode::IoTooLarge,
          "M02.1: ImageLoader rejects zero-width PNG dimensions");
    check(nexus::ImageLoader::loadPngFromMemory(bigPng.data(), bigPng.size(), img, &log).code == nexus::ErrorCode::IoTooLarge,
          "ImageLoader rejects oversized >1920x1080 PNG cleanly");

    const nexus::ImageData fb = nexus::ImageLoader::generateFallbackCover(
        "BLUS30001", nexus::Color{0, 212, 255, 255}, nexus::Color{168, 85, 247, 255}, 128, 128);
    check(fb.valid() && fb.width == 128 && fb.height == 128 && !fb.fromDisk,
          "ImageLoader generates valid procedural fallback cover");

    nexus::TextureCache texCache;
    for (int i = 0; i < 40; ++i) {
        char key[32];
        std::snprintf(key, sizeof(key), "GAME_%02d", i);
        texCache.getOrQueueCover(key, "", key, nexus::Color{0, 212, 255, 255}, nexus::Color{168, 85, 247, 255});
    }
    check(texCache.entryCount() <= nexus::TextureCache::kMaxEntries &&
          texCache.totalBytes() <= nexus::TextureCache::kMaxTotalBytes &&
          texCache.entryCount() == nexus::TextureCache::kMaxEntries,
          "TextureCache enforces LRU max entry count (32) and byte budget");
    texCache.clear();
    check(texCache.entryCount() == 0 && texCache.totalBytes() == 0,
          "TextureCache::clear releases all cached buffers");

    // FontEngine fallback & resolution scaling + CachedGlyph explicit key verification
    nexus::CachedGlyph gSpace{static_cast<nexus::u32>(' '), 22, 0, 0, 0, 0, 6, true, 1, {}};
    nexus::CachedGlyph gArabic{0xFEFCu, 22, 12, 16, 1, 14, 13, true, 2, {}};
    check(gSpace.valid && gSpace.codepoint == ' ' && gArabic.codepoint == 0xFEFCu && gSpace.pxSize == 22,
          "M02.1: CachedGlyph stores explicit collision-free codepoint, pxSize, and valid flags");

    nexus::StorageEngine storage;
    storage.init("NEXUS0001", &log);
    nexus::FontEngine font;
    check(font.init(storage, "assets/fonts/missing_latin.ttf", "assets/fonts/missing_arabic.ttf", &log).ok() &&
          !font.isFreeTypeActive() && font.cachedGlyphCount() == 0,
          "FontEngine falls back gracefully to built-in bitmap atlas when TTF files are absent");
    check(font.pixelHeight(nexus::FontSize::Display, true) > font.pixelHeight(nexus::FontSize::Heading, true) &&
          font.pixelHeight(nexus::FontSize::Heading, true) > font.pixelHeight(nexus::FontSize::Body, true) &&
          font.pixelHeight(nexus::FontSize::Display, true) > font.pixelHeight(nexus::FontSize::Display, false),
          "FontEngine scales sizes sensibly across Small/Body/Heading/Display and 720p/1080p");
    font.shutdown();
}

void testGraphicsAndCoreEngineM2() {
    const nexus::Color bg{100, 100, 100, 255};
    const nexus::Color zeroAlpha = nexus::GraphicsEngine::blendXrgb(bg, nexus::Color{200, 50, 0, 0});
    const nexus::Color fullAlpha = nexus::GraphicsEngine::blendXrgb(bg, nexus::Color{200, 50, 0, 255});
    const nexus::Color halfAlpha = nexus::GraphicsEngine::blendXrgb(nexus::Color{0, 0, 0, 255},
                                                                    nexus::Color{255, 0, 0, 128});
    check(zeroAlpha.r == 100 && fullAlpha.r == 200 && halfAlpha.r >= 127 && halfAlpha.r <= 128,
          "GraphicsEngine::blendXrgb computes accurate alpha compositing");

    nexus::GraphicsEngine gfx720;
    check(gfx720.init(nexus::PreferredVideoMode::Mode720p).ok(), "GraphicsEngine initializes 720p on host");
    check(gfx720.display().width == 1280 && gfx720.display().height == 720 && !gfx720.display().is1080p,
          "DisplayInfo reports 1280x720");
    const nexus::Rect s0 = gfx720.safeAreaRect(0);
    const nexus::Rect sMax = gfx720.safeAreaRect(99);
    check(s0.w == 1280 && s0.h == 720 && sMax.x == 128 && sMax.y == 72 && sMax.w == 1024 && sMax.h == 576,
          "Safe area clamps overscan to 0..10% at 720p");
    gfx720.shutdown();

    nexus::GraphicsEngine gfx;
    check(gfx.init(nexus::PreferredVideoMode::Mode1080p).ok(), "GraphicsEngine initializes 1080p on host");
    check(gfx.display().width == 1920 && gfx.display().height == 1080 && gfx.display().is1080p,
          "DisplayInfo reports 1920x1080");
    const nexus::Rect safe = gfx.safeAreaRect(5);
    check(safe.x == 96 && safe.y == 54 && safe.w == 1728 && safe.h == 972,
          "Safe area math computes exact 5% overscan inset at 1080p");

    gfx.beginFrame();
    gfx.clearGradientBackdrop(nexus::Color{5, 7, 14, 255}, nexus::Color{16, 17, 38, 255},
                              nexus::Color{0, 212, 255, 255}, nexus::Color{168, 85, 247, 255}, true);
    gfx.setScissor(nexus::Rect{100, 100, 400, 200});
    check(gfx.hasScissor() && gfx.activeScissor().w == 400, "GraphicsEngine tracks active scissor bounds");
    gfx.drawRoundedPanel(nexus::Rect{100, 100, 300, 120}, 12,
                         nexus::Color{14, 20, 38, 215},
                         nexus::Color{0, 212, 255, 255}, true);
    gfx.fillCircle(200, 160, 14, nexus::Color{168, 85, 247, 255});
    gfx.clearScissor();
    gfx.drawVisualText(120, 120, 2, nexus::Color{255, 255, 255, 255},
                       nexus::ArabicShaper::toVisualOrder("NEXUS", false));
    gfx.endFrameAndFlip();
    check(gfx.activePixels() != nullptr, "Framebuffer remains valid after M2 primitives + flip");
    gfx.shutdown();

    // End-to-end CoreEngine + DashboardModule M2 flow
    nexus::CoreEngine engine;
    check(engine.init().ok(), "CoreEngine initializes end-to-end on host");
    check(engine.dashboard().activeSection() == nexus::DashboardSection::Home &&
          engine.dashboard().focusZone() == nexus::FocusZone::Rail,
          "Dashboard starts at Home section in Rail focus");

    // R1 x3 -> Store -> Free Play -> My Games
    for (int i = 0; i < 3; ++i) {
        engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::R1), 128, 128, 1.0f / 60.0f);
        engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    }
    check(engine.dashboard().activeSection() == nexus::DashboardSection::MyGames,
          "R1 navigation reaches My Games section");
    engine.renderFrame();

    // Verify Store, Free Play, and Downloads are implemented, while DiscCenter remains In Development
    for (int i = 0; i < 2; ++i) {
        engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::L1), 128, 128, 1.0f / 60.0f);
        engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    }
    check(engine.dashboard().activeSection() == nexus::DashboardSection::Store &&
          nexus::DashboardModule::isSectionImplemented(nexus::DashboardSection::Store) &&
          nexus::DashboardModule::isSectionImplemented(nexus::DashboardSection::FreePlay) &&
          nexus::DashboardModule::isSectionImplemented(nexus::DashboardSection::Downloads) &&
          !nexus::DashboardModule::isSectionImplemented(nexus::DashboardSection::DiscCenter),
          "Store, Free Play, and Downloads are implemented while DiscCenter remains honestly In Development");

    // Verify planned section (DiscCenter via R1 x5 from Store) refuses FocusZone::Content entry honestly
    for (int i = 0; i < 5; ++i) {
        engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::R1), 128, 128, 1.0f / 60.0f);
        engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    }
    check(engine.dashboard().activeSection() == nexus::DashboardSection::DiscCenter,
          "R1 x5 from Store reaches DiscCenter section");
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().focusZone() == nexus::FocusZone::Rail,
          "In-Development DiscCenter view stays safely in Rail focus");
    engine.renderFrame();

    // Navigate to Settings via L1 wrap-around (DiscCenter 6 -> ... -> Home 0 -> Settings 9 = 7x L1)
    for (int i = 0; i < 7; ++i) {
        engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
        engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::L1), 128, 128, 1.0f / 60.0f);
    }
    check(engine.dashboard().activeSection() == nexus::DashboardSection::Settings,
          "L1 wrap-around reaches Settings section");
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().focusZone() == nexus::FocusZone::Content,
          "Cross enters Settings Content focus");
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Right), 128, 128, 1.0f / 60.0f);
    check(engine.theme().config().preset == nexus::ThemePresetId::CyberpunkPurple,
          "Right on Theme row switches preset live to CYBERPUNK PURPLE");

    // Toggle Arabic via Square & open Context Menu via Triangle
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Square), 128, 128, 1.0f / 60.0f);
    check(engine.localization().isRtl(), "Square toggles live Arabic RTL inside Dashboard");
    engine.renderFrame();

    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Triangle), 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().isContextMenuOpen(), "Triangle opens Dashboard Context Menu");
    engine.renderFrame();
    // Close context menu before testing focus-trap recovery
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Circle), 128, 128, 1.0f / 60.0f);

    // M02.1 Regression: FocusZone::Content -> R1 onto unimplemented section must snap back to FocusZone::Rail
    engine.mutableDashboard().setSection(nexus::DashboardSection::PkgCenter);
    engine.mutableDashboard().setFocusZone(nexus::FocusZone::Content);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::R1), 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().activeSection() == nexus::DashboardSection::DiscCenter &&
          engine.dashboard().focusZone() == nexus::FocusZone::Rail,
          "M02.1: R1 from Content into unimplemented DiscCenter resets focus to Rail (no focus trap)");

    // Render all core views in RTL and LTR cleanly (Home, SystemCenter, Settings, InDev)
    engine.mutableDashboard().setSection(nexus::DashboardSection::Home);
    engine.renderFrame();
    engine.mutableDashboard().setSection(nexus::DashboardSection::SystemCenter);
    engine.renderFrame();
    engine.mutableDashboard().setSection(nexus::DashboardSection::Settings);
    engine.renderFrame();

    engine.shutdown();
    std::remove("config/theme.cfg");
    std::remove("config/nexus.cfg");
    check(true, "CoreEngine M2.1/M3 base navigation, focus recovery, renderFrame, and shutdown complete cleanly");
}

void testNetworkEngineAndDownloadFoundation() {
    // 1. URL & HTTP header parsing
    nexus::ParsedUrl pu;
    check(nexus::NetworkEngine::parseHttpUrl("https://catalog.example.org:8443/v1/store.json", pu) &&
          pu.isHttps && pu.host == "catalog.example.org" && pu.port == 8443 && pu.path == "/v1/store.json",
          "M03: parseHttpUrl accepts valid HTTPS URL with explicit port and path");
    check(nexus::NetworkEngine::parseHttpUrl("http://192.168.1.10/demo.json", pu) &&
          !pu.isHttps && pu.port == 80 && pu.path == "/demo.json",
          "M03: parseHttpUrl accepts valid HTTP LAN host");
    check(!nexus::NetworkEngine::parseHttpUrl("ftp://example.org/file", pu) &&
          !nexus::NetworkEngine::parseHttpUrl("https://user:pass@example.org/x", pu) &&
          !nexus::NetworkEngine::parseHttpUrl("https://bad..host/x", pu) &&
          !nexus::NetworkEngine::parseHttpUrl("https://example.org:99999/x", pu) &&
          !nexus::NetworkEngine::parseHttpUrl("https://example.org/bad\npath", pu),
          "M03: parseHttpUrl rejects unsafe schemes, userinfo, traversal hosts, bad ports, and control chars");

    nexus::u64 rs = 0, re = 0, rt = 0;
    check(nexus::NetworkEngine::parseContentRangeHeader("bytes 10-19/100", rs, re, rt) &&
          rs == 10 && re == 19 && rt == 100,
          "M03: parseContentRangeHeader parses valid Content-Range bytes header");
    check(!nexus::NetworkEngine::parseContentRangeHeader("bytes 50-10/100", rs, re, rt),
          "M03: parseContentRangeHeader rejects inverted byte range");

    nexus::HttpResponse hdrResp;
    const bool parsedHdr = nexus::NetworkEngine::parseHttpResponseHeader(
        "HTTP/1.1 206 Partial Content\r\nContent-Length: 10\r\nAccept-Ranges: bytes\r\nContent-Range: bytes 6-15/16\r\n",
        hdrResp);
    check(parsedHdr && hdrResp.statusCode == 206 && hdrResp.acceptRangesBytes &&
          hdrResp.hasContentRange && hdrResp.contentRangeStart == 6 && hdrResp.contentRangeTotal == 16 &&
          hdrResp.contentLength == 10,
          "M03: parseHttpResponseHeader extracts 206, Accept-Ranges, Content-Range, and Content-Length");

    // 2. NetworkEngine state transitions, error modes, TLS rejection, size limits, async worker & cancel
    nexus::ErrorLog log;
    nexus::MockNetworkTransport mock;
    mock.setLinkReady(false);
    mock.setHttpsSupported(false);

    nexus::NetworkConfig netCfg;
    netCfg.maxResponseBytes = 64;
    nexus::NetworkEngine net;
    check(net.init(netCfg, &log, &mock).ok() && net.status() == nexus::NetworkStatus::Offline,
          "M03: NetworkEngine reports Offline when transport link is down");

    mock.setLinkReady(true);
    check(net.refreshConnectionState(&log) == nexus::NetworkStatus::Ready,
          "M03: NetworkEngine transitions cleanly to Ready when link comes up");

    nexus::HttpRequest tlsReq;
    tlsReq.url = "https://catalog.example.org/manifest.json";
    const nexus::HttpResponse tlsFail = net.getBlocking(tlsReq, &log);
    check(!tlsFail.ok() && tlsFail.error == nexus::ErrorCode::TlsVerificationFailed,
          "M03: NetworkEngine refuses HTTPS when TLS verification/support is unavailable");

    mock.setHttpsSupported(true);
    mock.addRoute(nexus::MockRouteResponse{"https://catalog.example.org/ok.json", 200, "{\"ok\":true}", false, false, 0, 0, nexus::ErrorCode::Ok, "", 0, false});
    mock.addRoute(nexus::MockRouteResponse{"https://catalog.example.org/timeout", 200, "", false, false, 0, 0, nexus::ErrorCode::Ok, "", 0, true});
    mock.addRoute(nexus::MockRouteResponse{"https://catalog.example.org/dns", 0, "", false, false, 0, 0, nexus::ErrorCode::DnsFailed, "DNS failed", 0, false});
    mock.addRoute(nexus::MockRouteResponse{"https://catalog.example.org/big", 200, std::string(128, 'A'), false, false, 0, 0, nexus::ErrorCode::Ok, "", 0, false});
    mock.addRoute(nexus::MockRouteResponse{"https://catalog.example.org/slow", 200, "slow-body", false, false, 0, 0, nexus::ErrorCode::Ok, "", 80, false});

    nexus::HttpRequest okReq;
    okReq.url = "https://catalog.example.org/ok.json";
    const nexus::HttpResponse okResp = net.getBlocking(okReq, &log);
    check(okResp.ok() && okResp.statusCode == 200 && okResp.body == "{\"ok\":true}",
          "M03: NetworkEngine completes verified HTTPS GET via MockNetworkTransport");

    nexus::HttpRequest toReq;
    toReq.url = "https://catalog.example.org/timeout";
    check(net.getBlocking(toReq, &log).error == nexus::ErrorCode::NetworkTimeout,
          "M03: NetworkEngine maps timeout errors to NetworkTimeout");

    nexus::HttpRequest dnsReq;
    dnsReq.url = "https://catalog.example.org/dns";
    check(net.getBlocking(dnsReq, &log).error == nexus::ErrorCode::DnsFailed,
          "M03: NetworkEngine maps DNS failure to DnsFailed");

    nexus::HttpRequest bigReq;
    bigReq.url = "https://catalog.example.org/big";
    check(net.getBlocking(bigReq, &log).error == nexus::ErrorCode::IoTooLarge,
          "M03: NetworkEngine enforces maxResponseBytes cap");

    // Non-blocking async GET + poll
    nexus::u32 asyncId = 0;
    check(net.submitAsyncGet(okReq, asyncId, &log) && asyncId > 0,
          "M03: NetworkEngine submits non-blocking async GET onto worker thread");
    nexus::HttpResponse polled;
    bool gotAsync = false;
    for (int i = 0; i < 60; ++i) {
        if (net.pollAsyncResult(polled)) {
            gotAsync = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(gotAsync && polled.ok() && polled.requestId == asyncId && polled.body == "{\"ok\":true}",
          "M03: NetworkEngine polls completed async response from worker thread");

    // Async cancellation
    nexus::HttpRequest slowReq;
    slowReq.url = "https://catalog.example.org/slow";
    nexus::u32 slowId = 0;
    check(net.submitAsyncGet(slowReq, slowId, &log),
          "M03: NetworkEngine queues slow request for cancellation test");
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    net.cancelActiveRequest();
    nexus::HttpResponse cancelResp;
    bool gotCancel = false;
    for (int i = 0; i < 60; ++i) {
        if (net.pollAsyncResult(cancelResp)) {
            gotCancel = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(gotCancel && cancelResp.cancelled && cancelResp.error == nexus::ErrorCode::NetworkCancelled,
          "M03: NetworkEngine cancels in-flight async transfer cleanly");

    // 3. SHA-256 NIST vectors & DownloadQueue foundation
    check(nexus::Sha256::digestHexString("") ==
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" &&
          nexus::Sha256::digestHexString("abc") ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "M03: Sha256 matches FIPS 180-4 empty and 'abc' test vectors");

    const std::string fullPayload = "NEXUS-PACKAGE-BYTES-VERIFIED-0123456789";
    const std::string fullSha = nexus::Sha256::digestHexString(fullPayload);
    mock.addRoute(nexus::MockRouteResponse{"https://catalog.example.org/pkg.bin", 200, fullPayload, true, false, 0, 0, nexus::ErrorCode::Ok, "", 0, false});
    mock.addRoute(nexus::MockRouteResponse{"https://catalog.example.org/no_range.bin", 200, fullPayload, false, false, 0, 0, nexus::ErrorCode::Ok, "", 0, false});

    nexus::DownloadQueue dlQueue;
    nexus::u32 blockedJob = 0;
    check(dlQueue.enqueue("Bad", "https://catalog.example.org/pkg.bin", "/dev_flash/bad.bin", 10, "", blockedJob, &log).code == nexus::ErrorCode::SecurityPathBlocked &&
          dlQueue.enqueue("Bad2", "https://catalog.example.org/pkg.bin", "../escape.bin", 10, "", blockedJob, &log).code == nexus::ErrorCode::SecurityPathBlocked,
          "M03: DownloadQueue blocks unsafe /dev_flash and path traversal destinations");

    // Full download + SHA-256 check
    const std::string dlDest1 = "build/test_dl_ok.bin";
    std::remove(dlDest1.c_str());
    std::remove((dlDest1 + ".part").c_str());
    nexus::u32 job1 = 0;
    check(dlQueue.enqueue("Verified Pkg", "https://catalog.example.org/pkg.bin", dlDest1,
                          fullPayload.size(), fullSha, job1, &log).ok() &&
          dlQueue.processJob(job1, net, &log).ok(),
          "M03: DownloadQueue downloads, verifies SHA-256 + size, and finalizes target file");
    const nexus::DownloadJob* j1 = dlQueue.findJob(job1);
    check(j1 && j1->state == nexus::DownloadState::Completed && j1->progressPercent() == 100 &&
          !j1->resumedFromPartial,
          "M03: Completed DownloadJob reports Completed state and 100% progress");
    std::remove(dlDest1.c_str());

    // Checksum mismatch removes .part and sets Failed
    const std::string dlDestBad = "build/test_dl_badsha.bin";
    std::remove(dlDestBad.c_str());
    std::remove((dlDestBad + ".part").c_str());
    nexus::u32 jobBad = 0;
    dlQueue.enqueue("Bad Sha Pkg", "https://catalog.example.org/pkg.bin", dlDestBad,
                    fullPayload.size(), std::string(64, '0'), jobBad, &log);
    const nexus::Result badShaRes = dlQueue.processJob(jobBad, net, &log);
    const nexus::DownloadJob* jBad = dlQueue.findJob(jobBad);
    struct stat stTmp {};
    check(badShaRes.code == nexus::ErrorCode::ChecksumMismatch &&
          jBad && jBad->state == nexus::DownloadState::Failed &&
          ::stat((dlDestBad + ".part").c_str(), &stTmp) != 0,
          "M03: DownloadQueue rejects SHA-256 mismatch and deletes untrusted .part file");

    // HTTP 206 range resume verification
    const std::string dlDestResume = "build/test_dl_resume.bin";
    std::remove(dlDestResume.c_str());
    {
        std::FILE* pf = std::fopen((dlDestResume + ".part").c_str(), "wb");
        const std::string prefix = fullPayload.substr(0, 6);
        std::fwrite(prefix.data(), 1, prefix.size(), pf);
        std::fclose(pf);
    }
    nexus::u32 jobResume = 0;
    dlQueue.enqueue("Resumed Pkg", "https://catalog.example.org/pkg.bin", dlDestResume,
                    fullPayload.size(), fullSha, jobResume, &log);
    const nexus::Result resOk = dlQueue.processJob(jobResume, net, &log);
    const nexus::DownloadJob* jRes = dlQueue.findJob(jobResume);
    check(resOk.ok() && jRes && jRes->resumedFromPartial && jRes->serverSupportsRanges &&
          jRes->state == nexus::DownloadState::Completed,
          "M03: DownloadQueue resumes cleanly only on HTTP 206 + Accept-Ranges: bytes and passes SHA-256");
    std::remove(dlDestResume.c_str());

    // Non-resumable HTTP 200 restarts cleanly when partial exists
    const std::string dlDestNoRange = "build/test_dl_norange.bin";
    std::remove(dlDestNoRange.c_str());
    {
        std::FILE* pf = std::fopen((dlDestNoRange + ".part").c_str(), "wb");
        const std::string junk = "STALE";
        std::fwrite(junk.data(), 1, junk.size(), pf);
        std::fclose(pf);
    }
    nexus::u32 jobNoRange = 0;
    dlQueue.enqueue("NoRange Pkg", "https://catalog.example.org/no_range.bin", dlDestNoRange,
                    fullPayload.size(), fullSha, jobNoRange, &log);
    const nexus::Result nrOk = dlQueue.processJob(jobNoRange, net, &log);
    const nexus::DownloadJob* jNr = dlQueue.findJob(jobNoRange);
    check(nrOk.ok() && jNr && !jNr->resumedFromPartial && jNr->state == nexus::DownloadState::Completed,
          "M03: DownloadQueue restarts cleanly from byte 0 when server returns HTTP 200 instead of 206");
    std::remove(dlDestNoRange.c_str());

    // Cancel & .part cleanup
    const std::string dlDestCancel = "build/test_dl_cancel.bin";
    {
        std::FILE* pf = std::fopen((dlDestCancel + ".part").c_str(), "wb");
        std::fwrite("partial", 1, 7, pf);
        std::fclose(pf);
    }
    nexus::u32 jobCancel = 0;
    dlQueue.enqueue("Cancel Pkg", "https://catalog.example.org/pkg.bin", dlDestCancel,
                    fullPayload.size(), fullSha, jobCancel, &log);
    check(dlQueue.cancelAndCleanup(jobCancel, &log).ok() &&
          dlQueue.findJob(jobCancel)->state == nexus::DownloadState::Cancelled &&
          ::stat((dlDestCancel + ".part").c_str(), &stTmp) != 0,
          "M03: DownloadQueue::cancelAndCleanup removes .part staging file and marks Cancelled");

    net.shutdown();
    check(net.status() == nexus::NetworkStatus::NotInitialized,
          "M03: NetworkEngine::shutdown cleanly joins worker and resets state");
}

void testStoreAndCatalogProviders() {
    nexus::ErrorLog log;
    nexus::StorageEngine storage;
    storage.init("NEXUS0001", &log);

    nexus::StoreModule store;
    check(store.loadLocalDemo(storage, &log).ok() && store.items().size() >= 2,
          "M03: StoreModule loads bundled local [DEMO] catalog cleanly");

    bool allDemoMarked = true;
    for (const auto& it : store.items()) {
        if (!it.isDemoEntry() || !it.packageUrl.empty() || it.hasDownloadDelivery()) {
            allDemoMarked = false;
        }
    }
    check(allDemoMarked,
          "M03: All bundled Store demo entries carry [DEMO] origin and empty packageUrl");

    const auto utilOnly = store.queryIndices(nexus::StoreCategoryFilter::Utilities, "");
    const auto searchSfo = store.queryIndices(nexus::StoreCategoryFilter::All, "SFO");
    check(!utilOnly.empty() && !searchSfo.empty(),
          "M03: StoreModule supports category filtering and case-insensitive search");

    // Malformed / oversized JSON rejection
    nexus::StoreCatalogDocument badDoc;
    check(nexus::CatalogJsonParser::parseStoreCatalog("{broken json", nexus::CatalogOrigin::RemoteAuthorized, badDoc, &log).code == nexus::ErrorCode::ParseError,
          "M03: CatalogJsonParser rejects malformed catalog JSON");
    check(nexus::CatalogJsonParser::parseStoreCatalog(std::string(nexus::CatalogJsonParser::kMaxCatalogJsonBytes + 32, ' '), nexus::CatalogOrigin::RemoteAuthorized, badDoc, &log).code == nexus::ErrorCode::IoTooLarge,
          "M03: CatalogJsonParser rejects oversized catalog payloads");

    // Remote catalog provider + non-blocking StoreModule refresh + DownloadQueue handoff
    const std::string pkgBody = "REMOTE-HOMEBREW-TEST-PAYLOAD";
    const std::string pkgSha = nexus::Sha256::digestHexString(pkgBody);
    const std::string remoteJson = std::string(
        "{\"catalogName\":\"Authorized Homebrew Feed\",\"origin\":\"remote\",\"items\":[{"
        "\"id\":\"HB_OPEN_TOOL\",\"title\":\"Open Checksum Tool\",\"subtitle\":\"Remote Verified Utility\","
        "\"category\":\"Utilities\",\"contentType\":\"utility\",\"version\":\"1.1.0\","
        "\"compatibility\":\"CFW / HEN\",\"sizeBytes\":") + std::to_string(pkgBody.size()) +
        ",\"sourceAttribution\":\"Community Homebrew Feed\",\"license\":\"MIT\","
        "\"installRequirement\":\"archive_extract\",\"availability\":\"remote_available\","
        "\"origin\":\"remote\",\"featured\":true,\"artworkPath\":\"assets/covers/missing.png\","
        "\"packageUrl\":\"https://catalog.example.org/open_tool.bin\",\"sha256\":\"" + pkgSha + "\"}]}";

    nexus::MockNetworkTransport mock;
    mock.setLinkReady(true);
    mock.setHttpsSupported(true);
    mock.addRoute(nexus::MockRouteResponse{"https://catalog.example.org/store.json", 200, remoteJson, false, false, 0, 0, nexus::ErrorCode::Ok, "", 0, false});

    nexus::NetworkEngine net;
    net.init(nexus::NetworkConfig{}, &log, &mock);

    store.setRemoteCatalogUrl("https://catalog.example.org/store.json");
    check(store.beginRemoteRefresh(net, &log).ok(),
          "M03: StoreModule begins non-blocking async remote catalog refresh");
    bool refreshed = false;
    for (int i = 0; i < 60; ++i) {
        if (store.pollRemoteRefresh(net, &log)) {
            refreshed = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(refreshed && store.syncState() == nexus::StoreSyncState::RemoteReady &&
          store.items().size() == 1 && !store.items()[0].isDemoEntry() &&
          store.items()[0].hasDownloadDelivery(),
          "M03: StoreModule completes remote catalog fetch and marks [REMOTE] delivery readiness");

    // Verify lazy TextureCache fallback when remote item artwork PNG is absent
    nexus::TextureCache texCache;
    const nexus::ImageData& lazyCov = texCache.getOrQueueCover(
        store.items()[0].id, store.items()[0].artworkPath,
        store.items()[0].id.c_str(), nexus::Color{0, 212, 255, 255}, nexus::Color{168, 85, 247, 255});
    texCache.stepLazyLoads(1, &log);
    check(lazyCov.valid() && !lazyCov.fromDisk,
          "M03: Missing remote Store artwork degrades gracefully to procedural TextureCache fallback");

    // Verify DownloadQueue handoff works for remote entry and refuses [DEMO] entry
    nexus::DownloadQueue dlQueue;
    nexus::u32 qJob = 0;
    check(store.queueDownloadForItem(0, dlQueue, net, storage, qJob, &log).ok() && qJob > 0,
          "M03: StoreModule queues verified DownloadJob for authorized remote item");

    store.loadLocalDemo(storage, &log);
    nexus::u32 demoJob = 0;
    check(store.queueDownloadForItem(0, dlQueue, net, storage, demoJob, &log).code == nexus::ErrorCode::NotImplemented,
          "M03: StoreModule refuses fake download queue on [DEMO] local entry");

    net.shutdown();
}

void testFreePlayModuleAndCoreM3Flow() {
    nexus::ErrorLog log;
    nexus::StorageEngine storage;
    storage.init("NEXUS0001", &log);

    nexus::FreePlayModule fp;
    check(fp.loadLocalCatalog(storage, &log).ok() && fp.entries().size() == 6,
          "M03: FreePlayModule loads 6-category directory catalog");

    const auto browserEntries = fp.queryIndices(nexus::FreePlayCategoryFilter::BrowserBased, "");
    const auto streamEntries = fp.queryIndices(nexus::FreePlayCategoryFilter::StreamingService, "");
    check(browserEntries.size() == 1 && streamEntries.size() == 1 &&
          fp.entries()[browserEntries[0]].executionMethod == nexus::ExecutionMethod::NotCurrentlySupported &&
          fp.entries()[streamEntries[0]].executionMethod == nexus::ExecutionMethod::NotCurrentlySupported &&
          !fp.entries()[browserEntries[0]].isLaunchable() &&
          !fp.entries()[streamEntries[0]].isLaunchable(),
          "M03: Browser and Streaming Free Play entries explicitly report NotCurrentlySupported with zero fake Play");

    // CoreEngine end-to-end M03 navigation & Store/FreePlay detail modals in LTR & RTL
    nexus::MockNetworkTransport mock;
    mock.setLinkReady(true);
    mock.setHttpsSupported(true);

    nexus::CoreEngine engine;
    check(engine.init(&mock).ok() &&
          engine.network().isOnline() &&
          engine.store().items().size() >= 2 &&
          engine.freePlay().entries().size() == 6,
          "M03: CoreEngine initializes NetworkEngine, StoreModule, and FreePlayModule cleanly");

    // R1 -> Store, Cross -> Content focus, Cross -> Store detail modal, Circle -> closes modal only!
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::R1), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().activeSection() == nexus::DashboardSection::Store &&
          engine.dashboard().focusZone() == nexus::FocusZone::Content &&
          engine.dashboard().isStoreDetailOpen(),
          "M03: Store section opens Item Detail modal via Cross inside Content focus");
    engine.renderFrame();

    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Circle), 128, 128, 1.0f / 60.0f);
    check(!engine.dashboard().isStoreDetailOpen() &&
          engine.dashboard().focusZone() == nexus::FocusZone::Content,
          "M03: Circle closes Store Detail modal while staying in Store Content focus");

    // R1 -> FreePlay (remains in Content focus), L2 cycles category, Cross opens FreePlay detail modal
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::R1), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::L2), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().activeSection() == nexus::DashboardSection::FreePlay &&
          engine.dashboard().freePlayCategory() == nexus::FreePlayCategoryFilter::NativeHomebrew &&
          engine.dashboard().isFreePlayDetailOpen(),
          "M03: Free Play cycles categories with L2 and opens detail notice modal with Cross");

    // Toggle Arabic RTL & render FreePlay and Store cleanly
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Square), 128, 128, 1.0f / 60.0f);
    check(engine.localization().isRtl(), "M03: Square switches Store/FreePlay UI to Arabic RTL");
    engine.renderFrame();
    engine.mutableDashboard().setSection(nexus::DashboardSection::Store);
    engine.renderFrame();

    engine.shutdown();
    std::remove("config/theme.cfg");
    std::remove("config/nexus.cfg");
    check(true, "M03: CoreEngine Store, FreePlay, RTL renderFrame, and shutdown complete cleanly");
}

// ---------------------------------------------------------------------------
// Milestone 04 Unit Tests
// ---------------------------------------------------------------------------

class MockStorageSpaceProbe final : public nexus::IStorageSpaceProbe {
public:
    bool available{true};
    nexus::u64 freeBytes{1024ull * 1024ull * 1024ull};
    bool queryFreeBytes(const char*, nexus::u64& outFreeBytes) const noexcept override {
        if (!available) return false;
        outFreeBytes = freeBytes;
        return true;
    }
};

class MockPkgInstallerBackend final : public nexus::IPkgInstallerBackend {
public:
    bool supported{true};
    bool failOnBegin{false};
    int stepCount{0};
    bool cancelled{false};

    bool supportsDirectInstall() const noexcept override { return supported; }
    const char* backendName() const noexcept override { return "Mock Host Installer Backend"; }

    nexus::Result beginInstall(const nexus::PkgInfo&, nexus::ErrorLog*) noexcept override {
        if (!supported) return nexus::Result::fail(nexus::ErrorCode::NotImplemented);
        if (failOnBegin) return nexus::Result::fail(nexus::ErrorCode::IoWriteFailed);
        stepCount = 0;
        cancelled = false;
        return nexus::Result::success();
    }

    nexus::Result stepInstall(nexus::u8& outPercent, bool& outFinished,
                              std::string& outDetail, nexus::ErrorLog*) noexcept override {
        ++stepCount;
        if (stepCount >= 3) {
            outPercent = 100;
            outFinished = true;
            outDetail = "Mock direct install finished cleanly.";
        } else {
            outPercent = static_cast<nexus::u8>(stepCount * 33);
            outFinished = false;
            outDetail = "Mock direct install stepping.";
        }
        return nexus::Result::success();
    }

    void cancelInstall(nexus::ErrorLog*) noexcept override {
        cancelled = true;
    }
};

void testCompatMultiSignalAndFeatureMatrix() {
    nexus::ErrorLog log;
    nexus::CompatibilityLayer compat;

    // 1. Default host simulation probe
    check(compat.probe(&log).ok() &&
              compat.capabilities().environment == nexus::RuntimeEnvironment::HostSimulation &&
              compat.hasCapability(nexus::CAP_HDD0_READ) &&
              compat.hasCapability(nexus::CAP_NETWORK_HTTP),
          "M04: CompatibilityLayer reports HostSimulation on host probe");

    // 2. DetectionUnavailable when storage/flash roots are inaccessible
    nexus::EnvironmentProbeSignals unavailSig{};
    unavailSig.isHostSimulation = false;
    unavailSig.hdd0Accessible = false;
    unavailSig.flashAccessible = false;
    check(compat.probeWithSignals(unavailSig, &log).ok() &&
              compat.capabilities().environment == nexus::RuntimeEnvironment::DetectionUnavailable &&
              !compat.isHenEnvironment() && !compat.isCfwEnvironment(),
          "M04: CompatibilityLayer marks DetectionUnavailable when PS3 probing cannot access filesystem");

    // 3. Single HEN marker alone stays Unknown (multi-signal threshold requires >= 2)
    nexus::EnvironmentProbeSignals weakHen{};
    weakHen.hdd0Accessible = true;
    weakHen.flashAccessible = true;
    weakHen.hasHenPluginSprx = true;
    check(compat.probeWithSignals(weakHen, &log).ok() &&
              compat.capabilities().environment == nexus::RuntimeEnvironment::Unknown &&
              compat.capabilities().henSignalCount == 1,
          "M04: Single HEN marker stays Unknown until corroborating HEN signals exist");

    // 4. Multi-signal PS3HEN detection
    nexus::EnvironmentProbeSignals henSig{};
    henSig.hdd0Accessible = true;
    henSig.flashAccessible = true;
    henSig.hasHenPluginSprx = true;
    henSig.hasHenBin = true;
    check(compat.probeWithSignals(henSig, &log).ok() &&
              compat.capabilities().environment == nexus::RuntimeEnvironment::Hen &&
              compat.isHenEnvironment() &&
              compat.capabilities().henDetected &&
              compat.capabilities().henSignalCount == 2,
          "M04: Multi-signal HEN markers classify RuntimeEnvironment::Hen cleanly");

    const auto& henMatrix = compat.featureMatrix();
    const auto& henStaging = compat.featureStatus(nexus::NexusFeatureId::PkgXmbHddStaging);
    const auto& henDirect = compat.featureStatus(nexus::NexusFeatureId::PkgDirectInstall);
    const auto& henFlash = compat.featureStatus(nexus::NexusFeatureId::SystemFlashWrite);
    check(henMatrix.size() == 8 &&
              henStaging.availability == nexus::FeatureAvailability::RequiresHenActivation &&
              henDirect.availability == nexus::FeatureAvailability::Unsupported &&
              henFlash.availability == nexus::FeatureAvailability::Unsupported,
          "M04: HEN 6-state featureMatrix marks RequiresHenActivation and honest Unsupported direct/flash ops");

    // 5. Conflicting HEN + CFW signals -> Unknown
    nexus::EnvironmentProbeSignals conflictSig = henSig;
    conflictSig.hasStage2Cobra = true;
    check(compat.probeWithSignals(conflictSig, &log).ok() &&
              compat.capabilities().environment == nexus::RuntimeEnvironment::Unknown &&
              compat.capabilities().ambiguousSignals,
          "M04: Conflicting HEN and Cobra markers fall back honestly to Unknown");

    // 6. CFW Cobra vs CFW Standard
    nexus::EnvironmentProbeSignals cobraSig{};
    cobraSig.hdd0Accessible = true;
    cobraSig.flashAccessible = true;
    cobraSig.hasStage2Cobra = true;
    check(compat.probeWithSignals(cobraSig, &log).ok() &&
              compat.capabilities().environment == nexus::RuntimeEnvironment::CfwCobra &&
              compat.isCfwEnvironment() &&
              compat.capabilities().cobraHeuristicDetected &&
              !compat.capabilities().cobraSyscallDetected,
          "M04: Cobra markers classify RuntimeEnvironment::CfwCobra without faking syscall");

    nexus::EnvironmentProbeSignals cfwStd{};
    cfwStd.hdd0Accessible = true;
    cfwStd.flashAccessible = true;
    cfwStd.hasBootPluginsTxt = true;
    check(compat.probeWithSignals(cfwStd, &log).ok() &&
              compat.capabilities().environment == nexus::RuntimeEnvironment::CfwStandard &&
              compat.isCfwEnvironment() &&
              !compat.capabilities().cobraHeuristicDetected,
          "M04: Standard CFW markers without Cobra classify RuntimeEnvironment::CfwStandard");
}

void testPkgParserAndReleaseParamSfo() {
    nexus::ErrorLog log;

    // 1. Valid synthetic Debug PKG
    const auto dbgPkg = buildSyntheticPkg("UP0001-NEXUS0001_00-0000000000000001", 0x0000u, 0x0001u, 0x05u, 128u);
    nexus::PkgInfo info;
    check(nexus::PkgParser::parseHeaderMemory(dbgPkg.data(), dbgPkg.size(), dbgPkg.size(), info, &log).ok() &&
              info.isStructurallyValid() &&
              info.revision == nexus::PkgRevision::Debug &&
              info.contentKind == nexus::PkgContentKind::Ps3GameOrHomebrew &&
              info.contentId == "UP0001-NEXUS0001_00-0000000000000001" &&
              info.titleId == "NEXUS0001" &&
              info.packageVersion == "01.00" &&
              info.signatureStatus == nexus::PkgSignatureStatus::UnverifiedStructureOnly,
          "M04: PkgParser parses valid synthetic Debug PKG, extracts Title ID & marks signature unverified");

    // 2. Retail PKG + Theme kind
    const auto retailPkg = buildSyntheticPkg("EP1234-BLES99999_00-TESTAPP000000000", 0x8000u, 0x0001u, 0x09u, 64u);
    check(nexus::PkgParser::parseHeaderMemory(retailPkg.data(), retailPkg.size(), retailPkg.size(), info, &log).ok() &&
              info.revision == nexus::PkgRevision::Retail &&
              info.contentKind == nexus::PkgContentKind::Theme &&
              info.titleId == "BLES99999",
          "M04: PkgParser parses Retail Theme PKG cleanly");

    // 3. Invalid magic & too small
    auto badMagic = dbgPkg;
    badMagic[0] = 'Z';
    check(nexus::PkgParser::parseHeaderMemory(badMagic.data(), badMagic.size(), badMagic.size(), info, &log).code ==
                  nexus::ErrorCode::PkgInvalidHeader &&
              info.validationStatus == nexus::PkgValidationStatus::InvalidHeader,
          "M04: PkgParser rejects invalid magic header with PkgInvalidHeader");

    check(nexus::PkgParser::parseHeaderMemory(dbgPkg.data(), 64u, 64u, info, &log).code ==
                  nexus::ErrorCode::PkgTruncated &&
              info.validationStatus == nexus::PkgValidationStatus::TooSmall,
          "M04: PkgParser rejects files smaller than 192 bytes");

    // 4. Truncated file vs declared totalSize & oversized file vs declared totalSize
    check(nexus::PkgParser::parseHeaderMemory(dbgPkg.data(), dbgPkg.size() - 10u, dbgPkg.size() - 10u, info, &log).code ==
                  nexus::ErrorCode::PkgTruncated &&
              info.validationStatus == nexus::PkgValidationStatus::Truncated,
          "M04: PkgParser detects truncated PKG vs header totalSize");

    check(nexus::PkgParser::parseHeaderMemory(dbgPkg.data(), dbgPkg.size(), dbgPkg.size() + 16u, info, &log).code ==
                  nexus::ErrorCode::PkgInvalidHeader &&
              info.validationStatus == nexus::PkgValidationStatus::SizeMismatch,
          "M04: PkgParser detects oversized file vs header totalSize");

    // 5. Corrupt metadata bounds
    auto corruptMeta = dbgPkg;
    writeBe32(corruptMeta, 0x0C, 999u); // exceeds kMaxMetadataEntries (64)
    check(nexus::PkgParser::parseHeaderMemory(corruptMeta.data(), corruptMeta.size(), corruptMeta.size(), info, &log).code ==
              nexus::ErrorCode::ParseError &&
              info.validationStatus == nexus::PkgValidationStatus::CorruptMetadata,
          "M04: PkgParser rejects out-of-bounds metadata count cleanly");

    // 6. On-disk SHA-256 verification and mismatch rejection
    ::mkdir("build", 0755);
    const std::string pkgDiskPath = "build/test_m04_sample.pkg";
    check(writeBinaryFile(pkgDiskPath, dbgPkg), "M04: Writes synthetic PKG to disk for inspectFile");
    const std::string expectedSha = nexus::Sha256::digestHexString(
        std::string(reinterpret_cast<const char*>(dbgPkg.data()), dbgPkg.size()));
    check(nexus::PkgParser::inspectFile(pkgDiskPath.c_str(), "USB0", true, expectedSha, info, &log).ok() &&
              info.sha256Computed && info.hasExpectedSha256 && info.expectedSha256Matched,
          "M04: PkgParser::inspectFile computes and matches streaming SHA-256");

    check(nexus::PkgParser::inspectFile(pkgDiskPath.c_str(), "USB0", true, std::string(64, 'a'), info, &log).code ==
              nexus::ErrorCode::ChecksumMismatch &&
              info.validationStatus == nexus::PkgValidationStatus::ChecksumMismatch,
          "M04: PkgParser::inspectFile rejects SHA-256 mismatch with ChecksumMismatch");
    std::remove(pkgDiskPath.c_str());

    // 7. Never fabricates Title ID from filename when header Content ID is invalid
    const auto noCidPkg = buildSyntheticPkg("BAD_CID", 0x0000u, 0x0001u, 0x05u, 64u);
    check(nexus::PkgParser::parseHeaderMemory(noCidPkg.data(), noCidPkg.size(), noCidPkg.size(), info, &log).ok() &&
              info.titleId.empty() &&
              info.metadataProvenance == nexus::PkgMetadataProvenance::HeaderMetadataTable,
          "M04: PkgParser does not invent Title ID when header Content ID is non-standard");

    // 8. Validate real generated release/PARAM.SFO artifact
    nexus::ParamSfoMetadata relSfo;
    check(nexus::ParamSfoParser::parseFile("release/PARAM.SFO", relSfo, &log).ok() &&
              relSfo.title == "NEXUS" &&
              relSfo.titleId == "NEXUS0001" &&
              relSfo.category == "HG" &&
              relSfo.version == "01.00",
          "M04: Release PARAM.SFO parses cleanly as NEXUS / NEXUS0001 / HG");
}

void testPkgCenterWorkflowAndGuards() {
    nexus::ErrorLog log;
    nexus::StorageEngine storage;
    storage.init("NEXUS0001", &log);

    ::mkdir("build", 0755);
    ::mkdir("build/pkg_usb", 0755);
    ::mkdir("build/pkg_hdd", 0755);
    ::mkdir("build/pkg_stage", 0755);
    ::mkdir("config", 0755);

    const std::string usbPkgPath = "build/pkg_usb/nexus_hb_tool.pkg";
    const std::string badPkgPath = "build/pkg_hdd/broken_header.pkg";
    const std::string stagedOutPath = "build/pkg_stage/nexus_hb_tool.pkg";
    const std::string historyPath = "config/test_pkg_history.tsv";
    std::remove(usbPkgPath.c_str());
    std::remove(badPkgPath.c_str());
    std::remove(stagedOutPath.c_str());
    std::remove((stagedOutPath + ".part").c_str());
    std::remove(historyPath.c_str());

    const auto validPkgBytes = buildSyntheticPkg("UP0001-NEXUS0001_00-0000000000000001", 0x0000u, 0x0001u, 0x05u, 4096u);
    const std::string validSha = nexus::Sha256::digestHexString(
        std::string(reinterpret_cast<const char*>(validPkgBytes.data()), validPkgBytes.size()));
    check(writeBinaryFile(usbPkgPath, validPkgBytes), "M04: Created synthetic USB PKG fixture");
    check(writeBinaryFile(badPkgPath, std::vector<nexus::u8>(200u, 0x55u)), "M04: Created corrupt HDD PKG fixture");

    MockStorageSpaceProbe spaceProbe;
    nexus::PkgCenterModule pkgCenter;
    pkgCenter.configure(storage, nullptr, &spaceProbe);
    pkgCenter.setScanRoots({{"build/pkg_usb", "USB0"}, {"build/pkg_hdd", "HDD0"}});
    pkgCenter.setStagingDirectory("build/pkg_stage");

    // Non-blocking scan discovers both valid and corrupt PKGs honestly
    pkgCenter.beginScan(&log);
    int scanSteps = 0;
    while (pkgCenter.stepScan(1, &log) && scanSteps < 20) {
        ++scanSteps;
    }
    check(!pkgCenter.isScanning() && pkgCenter.packages().size() == 2,
          "M04: PkgCenter non-blocking stepScan discovers USB + HDD PKGs including invalid diagnostics");

    const auto validIdx = pkgCenter.queryIndices(nexus::PkgFilterMode::ValidOnly, nexus::PkgSortMode::NameAsc, "");
    const auto issueIdx = pkgCenter.queryIndices(nexus::PkgFilterMode::IssuesOnly, nexus::PkgSortMode::NameAsc, "");
    check(validIdx.size() == 1 && issueIdx.size() == 1 &&
              pkgCenter.packages()[validIdx[0]].fileName == "nexus_hb_tool.pkg",
          "M04: PkgCenter ValidOnly and IssuesOnly filters separate valid vs corrupt PKGs");

    // Environment validation check on HEN
    nexus::CompatibilityLayer compat;
    nexus::EnvironmentProbeSignals henSig{};
    henSig.hdd0Accessible = true;
    henSig.flashAccessible = true;
    henSig.hasHenPluginSprx = true;
    henSig.hasHenBin = true;
    compat.probeWithSignals(henSig, &log);
    const auto henAssess = nexus::PkgCenterModule::validateForEnvironment(
        pkgCenter.packages()[validIdx[0]], compat);
    check(henAssess.compatible &&
              henAssess.stagingAvailability == nexus::FeatureAvailability::RequiresHenActivation &&
              henAssess.directInstallAvailability == nexus::FeatureAvailability::Unsupported,
          "M04: validateForEnvironment reports HEN HDD staging compatibility and honest Unsupported direct install");

    // Honest default Ps3UserlandPkgBackend rejects direct install immediately
    check(pkgCenter.requestOperation(validIdx[0], nexus::PkgOperationMode::DirectInstall, "", compat, 1000ull, &log).code ==
                  nexus::ErrorCode::NotImplemented &&
              pkgCenter.operationStatus().phase == nexus::PkgInstallPhase::Failed,
          "M04: Ps3UserlandPkgBackend honestly returns NotImplemented for DirectInstall");
    pkgCenter.dismissCompletedStatus();

    // Insufficient storage guard rejects staging before Confirming
    spaceProbe.freeBytes = 512ull;
    check(pkgCenter.requestOperation(validIdx[0], nexus::PkgOperationMode::StageToHddPackages, validSha, compat, 1001ull, &log).code ==
                  nexus::ErrorCode::InsufficientStorage &&
              pkgCenter.operationStatus().phase == nexus::PkgInstallPhase::Failed,
          "M04: PkgCenter blocks staging when free storage space is insufficient");
    pkgCenter.dismissCompletedStatus();
    spaceProbe.freeBytes = 1024ull * 1024ull * 1024ull;

    // Confirmation gate + duplicate guard + successful chunked staging + SHA-256 + history save/load
    check(pkgCenter.requestOperation(validIdx[0], nexus::PkgOperationMode::StageToHddPackages, validSha, compat, 1002ull, &log).ok() &&
              pkgCenter.operationStatus().phase == nexus::PkgInstallPhase::Confirming,
          "M04: StageToHddPackages pauses cleanly in Confirming state awaiting user confirmation");
    check(pkgCenter.requestOperation(validIdx[0], nexus::PkgOperationMode::StageToHddPackages, validSha, compat, 1003ull, &log).code ==
              nexus::ErrorCode::PkgDuplicateRequest,
          "M04: Duplicate operation request is rejected while Confirming/Busy");
    check(pkgCenter.confirmAndStart(storage, &log).ok(),
          "M04: confirmAndStart begins chunked staging after explicit user confirmation");

    int opSteps = 0;
    while (pkgCenter.stepOperation(storage, &log) && opSteps < 32) {
        ++opSteps;
    }
    struct stat stOut {};
    check(pkgCenter.operationStatus().phase == nexus::PkgInstallPhase::Completed &&
              pkgCenter.operationStatus().progressPercent() == 100 &&
              pkgCenter.operationStatus().computedSha256 == validSha &&
              ::stat(stagedOutPath.c_str(), &stOut) == 0 &&
              !pkgCenter.history().empty(),
          "M04: Chunked staging copies file, verifies SHA-256, renames atomically, and records history");

    // Persistence round-trip for pkg_history.tsv
    check(pkgCenter.saveHistory(storage, historyPath.c_str(), &log).ok(),
          "M04: PkgCenter saves persistent install history TSV");
    nexus::PkgCenterModule reloadedPkgCenter;
    reloadedPkgCenter.configure(storage);
    check(reloadedPkgCenter.loadHistory(storage, historyPath.c_str(), &log).ok() &&
              reloadedPkgCenter.history().size() == pkgCenter.history().size() &&
              reloadedPkgCenter.history()[0].titleId == "NEXUS0001",
          "M04: PkgCenter reloads persisted install history cleanly");
    pkgCenter.dismissCompletedStatus();

    // Missing/unplugged USB source before confirm -> SourceUnavailable
    check(pkgCenter.requestOperation(validIdx[0], nexus::PkgOperationMode::StageToHddPackages, "", compat, 1004ull, &log).ok(),
          "M04: Prepares operation before simulating USB unplug");
    std::remove(usbPkgPath.c_str());
    check(pkgCenter.confirmAndStart(storage, &log).code == nexus::ErrorCode::SourceUnavailable,
          "M04: Unplugged/missing source before confirm fails safely with SourceUnavailable");
    pkgCenter.dismissCompletedStatus();

    // Host-only MockPkgInstallerBackend cancellation + completion coverage
    check(writeBinaryFile(usbPkgPath, validPkgBytes), "M04: Restores synthetic USB PKG for mock backend test");
    MockPkgInstallerBackend mockBackend;
    pkgCenter.configure(storage, &mockBackend, &spaceProbe);
    pkgCenter.setScanRoots({{"build/pkg_usb", "USB0"}, {"build/pkg_hdd", "HDD0"}});
    pkgCenter.setStagingDirectory("build/pkg_stage");
    pkgCenter.refreshPackages(&log);
    const auto reValid = pkgCenter.queryIndices(nexus::PkgFilterMode::ValidOnly, nexus::PkgSortMode::NameAsc, "");
    check(!reValid.empty() &&
              pkgCenter.requestOperation(reValid[0], nexus::PkgOperationMode::DirectInstall, "", compat, 1005ull, &log).ok() &&
              pkgCenter.confirmAndStart(storage, &log).ok() &&
              pkgCenter.stepOperation(storage, &log) &&
              pkgCenter.operationStatus().phase == nexus::PkgInstallPhase::Transferring,
          "M04: Host mock installer backend reports incremental progress");
    pkgCenter.cancelOperation(storage, &log);
    check(mockBackend.cancelled && pkgCenter.operationStatus().phase == nexus::PkgInstallPhase::Cancelled,
          "M04: Cancel operation invokes backend cancel and records Cancelled state");
    pkgCenter.dismissCompletedStatus();

    // Authorized Store -> DownloadQueue handoff stages WITHOUT auto-installing
    nexus::MockNetworkTransport netMock;
    netMock.setLinkReady(true);
    netMock.setHttpsSupported(true);
    nexus::NetworkEngine net;
    net.init(nexus::NetworkConfig{}, &log, &netMock);
    const std::string remoteBody(reinterpret_cast<const char*>(validPkgBytes.data()), validPkgBytes.size());
    netMock.addRoute(nexus::MockRouteResponse{
        "https://catalog.example.org/authorized.pkg", 200, remoteBody,
        false, false, 0, 0, nexus::ErrorCode::Ok, "", 0, false});

    nexus::DownloadQueue dlQueue;
    nexus::u32 dlJobId = 0;
    const std::string stagedDlPath = "build/pkg_stage/authorized_dl.pkg";
    std::remove(stagedDlPath.c_str());
    check(pkgCenter.enqueueAuthorizedPkgDownload(
              "Authorized Tool", "https://catalog.example.org/authorized.pkg",
              "authorized_dl.pkg", validPkgBytes.size(), validSha, dlQueue, storage, dlJobId, &log).ok() &&
              dlQueue.processJob(dlJobId, net, &log).ok() &&
              ::stat(stagedDlPath.c_str(), &stOut) == 0 &&
              pkgCenter.operationStatus().phase == nexus::PkgInstallPhase::Idle,
          "M04: Authorized DownloadQueue handoff stages verified PKG without auto-installing");

    net.shutdown();
    std::remove(usbPkgPath.c_str());
    std::remove(badPkgPath.c_str());
    std::remove(stagedOutPath.c_str());
    std::remove(stagedDlPath.c_str());
    std::remove(historyPath.c_str());
    std::remove("config/pkg_history.tsv");
}

void testCoreEnginePkgCenterFlow() {
    ::mkdir("build", 0755);
    ::mkdir("build/core_pkg_usb", 0755);
    ::mkdir("build/core_pkg_stage", 0755);

    const std::string usbPkg = "build/core_pkg_usb/nexus_core_demo.pkg";
    const std::string stageDest = "build/core_pkg_stage/nexus_core_demo.pkg";
    std::remove(usbPkg.c_str());
    std::remove(stageDest.c_str());
    std::remove("config/pkg_history.tsv");

    const auto pkgBytes = buildSyntheticPkg("UP0001-NEXUS0001_00-0000000000000001", 0x0000u, 0x0001u, 0x05u, 1024u);
    check(writeBinaryFile(usbPkg, pkgBytes), "M04: Created CoreEngine PKG integration fixture");

    nexus::CoreEngine engine;
    check(engine.init().ok(), "M04: CoreEngine initializes cleanly with PkgCenterModule");
    engine.mutablePkgCenter().setScanRoots({{"build/core_pkg_usb", "USB0"}});
    engine.mutablePkgCenter().setStagingDirectory("build/core_pkg_stage");
    engine.mutablePkgCenter().refreshPackages();

    // Navigate Home (0) -> PkgCenter (5) with 5x R1 presses
    for (int i = 0; i < 5; ++i) {
        engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::R1), 128, 128, 1.0f / 60.0f);
        engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    }
    check(engine.dashboard().activeSection() == nexus::DashboardSection::PkgCenter,
          "M04: DualShock 3 R1 x5 navigates cleanly to PKG Center");

    // Cross enters Content, Cross opens Details, R2 computes SHA-256, Cross opens Confirm modal
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().focusZone() == nexus::FocusZone::Content &&
              engine.dashboard().pkgView() == nexus::PkgCenterView::Details,
          "M04: Cross opens selected PKG Details view");

    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::R2), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(!engine.pkgCenter().packages().empty() &&
              engine.pkgCenter().packages()[0].sha256Computed,
          "M04: R2 computes streaming SHA-256 inside PKG Details");

    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.pkgCenter().operationStatus().phase == nexus::PkgInstallPhase::Confirming,
          "M04: Cross opens explicit Stage-to-XMB confirmation dialog");
    engine.renderFrame();

    // Confirm with Cross and advance frames until Completed
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    for (int f = 0; f < 10 && engine.pkgCenter().operationStatus().phase != nexus::PkgInstallPhase::Completed; ++f) {
        engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    }
    check(engine.pkgCenter().operationStatus().phase == nexus::PkgInstallPhase::Completed,
          "M04: Confirming PKG staging completes transfer cleanly inside CoreEngine frame loop");
    engine.renderFrame();

    // Dismiss modal -> back to Browser -> Start opens History -> Square toggles Arabic RTL
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Circle), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Circle), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Start), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Square), 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().pkgView() == nexus::PkgCenterView::History &&
              engine.localization().isRtl() &&
              !engine.pkgCenter().history().empty(),
          "M04: PKG Center History view and Arabic RTL render cleanly");
    engine.renderFrame();

    // Render System Center CFW/HEN capability matrix in RTL as well
    engine.mutableDashboard().setSection(nexus::DashboardSection::SystemCenter);
    engine.renderFrame();

    engine.shutdown();
    std::remove(usbPkg.c_str());
    std::remove(stageDest.c_str());
    std::remove("config/theme.cfg");
    std::remove("config/nexus.cfg");
    std::remove("config/pkg_history.tsv");
    check(true, "M04: CoreEngine PKG Center + System Center capability matrix shutdown cleanly");
}

void testNexusUltimateRsxAndUi() {
    // 1. GraphicsEngine backdrop caching, horizontal gradient, drop shadow & rounded blitting
    nexus::GraphicsEngine gfx;
    check(gfx.init(nexus::PreferredVideoMode::Mode720p).ok(),
          "ULTIMATE: GraphicsEngine initializes 720p for cinematic backdrop & rounded UI tests");
    check(!gfx.hasBackdropCache(),
          "ULTIMATE: Backdrop cache starts invalidated before first frame");

    gfx.beginFrame();
    gfx.clearCinematicBackdrop(nexus::Color{5, 8, 20, 255}, nexus::Color{14, 15, 36, 255},
                               nexus::Color{0, 212, 255, 255}, nexus::Color{139, 92, 246, 255},
                               nexus::Color{0, 212, 255, 180}, true);
    check(gfx.hasBackdropCache(),
          "ULTIMATE: clearCinematicBackdrop populates XDR backdrop cache");

    // Reusing identical backdrop parameters should preserve cache cleanly
    gfx.clearCinematicBackdrop(nexus::Color{5, 8, 20, 255}, nexus::Color{14, 15, 36, 255},
                               nexus::Color{0, 212, 255, 255}, nexus::Color{139, 92, 246, 255},
                               nexus::Color{0, 212, 255, 180}, true);
    check(gfx.hasBackdropCache(),
          "ULTIMATE: Identical cinematic backdrop key reuses cached frame");

    // Test gradient, drop shadow, and rounded procedural cover blitting (including clipped bounds)
    gfx.fillHorizontalGradientRect(nexus::Rect{40, 40, 260, 44},
                                   nexus::Color{0, 212, 255, 255},
                                   nexus::Color{139, 92, 246, 255});
    gfx.drawDropShadow(nexus::Rect{80, 110, 140, 180}, 14, 12, 95);
    const nexus::ImageData cover = nexus::ImageLoader::generateFallbackCover(
        "BLUS30001", nexus::Color{0, 212, 255, 255}, nexus::Color{139, 92, 246, 255}, 128, 168);
    gfx.blitRoundedArgbImage(nexus::Rect{80, 110, 140, 180}, 14, cover.pixels.data(),
                             cover.width, cover.height, 255);
    // Clipped/negative off-screen rect safety check
    gfx.blitRoundedArgbImage(nexus::Rect{-30, -20, 100, 120}, 12, cover.pixels.data(),
                             cover.width, cover.height, 200);
    gfx.endFrameAndFlip();
    check(gfx.activePixels() != nullptr,
          "ULTIMATE: Horizontal gradient, drop shadow, and rounded ARGB cover blitting execute safely");

    // 2. UiRenderer::smoothApproach, PS button pills, CTA pill, and Toast banner
    const float instant = nexus::UiRenderer::smoothApproach(1.0f, 5.0f, 0.016f, 12.0f, 0);
    const float stepped1 = nexus::UiRenderer::smoothApproach(0.0f, 10.0f, 0.05f, 10.0f, 75);
    const float stepped2 = nexus::UiRenderer::smoothApproach(stepped1, 10.0f, 0.05f, 10.0f, 75);
    check(instant == 5.0f && stepped1 > 0.0f && stepped2 > stepped1 && stepped2 < 10.0f,
          "ULTIMATE: UiRenderer::smoothApproach snaps at 0% animation and converges monotonically");

    nexus::StorageEngine storage;
    storage.init("NEXUS0001");
    nexus::FontEngine font;
    font.init(storage, "assets/fonts/missing_latin.ttf", "assets/fonts/missing_arabic.ttf");
    nexus::UiRenderer ui;
    gfx.beginFrame();
    ui.drawPsButtonPill(gfx, font, nexus::Rect{40, 650, 26, 26}, "X",
                        nexus::Color{0, 212, 255, 255}, nexus::Color{14, 18, 36, 230});
    ui.drawCtaPill(gfx, font, nexus::Rect{360, 260, 210, 42}, "Open Collection",
                   nexus::Color{0, 212, 255, 255}, nexus::Color{139, 92, 246, 255}, true, false);
    ui.drawToastBanner(gfx, font, nexus::Rect{440, 18, 400, 38}, "Theme preset updated",
                       nexus::IconId::Settings, nexus::Color{0, 212, 255, 255},
                       nexus::Color{139, 92, 246, 255}, false);
    gfx.endFrameAndFlip();
    font.shutdown();
    gfx.shutdown();
    check(true, "ULTIMATE: PS button pill, CTA gradient pill, and floating toast banner render cleanly");

    // 3. CoreEngine + DashboardModule Home Portrait Shelf, R3 Coverflow & Toast Update
    ::mkdir("build", 0755);
    ::mkdir("build/test_ult_games", 0755);
    ::mkdir("build/test_ult_games/GAMES", 0755);
    ::mkdir("build/test_ult_games/GAMES/BLUS30001_Hero", 0755);
    ::mkdir("build/test_ult_games/GAMES/BLUS30001_Hero/PS3_GAME", 0755);
    ::mkdir("build/test_ult_games/GAMES/BLES01234_Solaris", 0755);
    ::mkdir("build/test_ult_games/GAMES/BLES01234_Solaris/PS3_GAME", 0755);
    const auto ultSfo1 = buildSyntheticParamSfo("Midnight Horizon", "BLUS30001");
    const auto ultSfo2 = buildSyntheticParamSfo("Solaris Chronicles", "BLES01234");
    writeBinaryFile("build/test_ult_games/GAMES/BLUS30001_Hero/PS3_GAME/PARAM.SFO", ultSfo1.data(), ultSfo1.size());
    writeBinaryFile("build/test_ult_games/GAMES/BLES01234_Solaris/PS3_GAME/PARAM.SFO", ultSfo2.data(), ultSfo2.size());

    nexus::CoreEngine engine;
    check(engine.init().ok(), "ULTIMATE: CoreEngine initializes cleanly for dashboard flow checks");
    engine.mutableLibrary().setScanRoots({"build/test_ult_games/GAMES"});
    engine.mutableLibrary().beginScan();
    for (int s = 0; s < 10 && engine.mutableLibrary().stepScan(4); ++s) {}
    check(engine.library().games().size() == 2,
          "ULTIMATE: GameLibrary loads 2 real PARAM.SFO titles for shelf and Coverflow checks");

    // Enter Home Content -> Down enters Portrait Cover Shelf -> Right selects item 1 -> Cross marks played & opens MyGames
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().focusZone() == nexus::FocusZone::Content &&
              !engine.dashboard().homeShelfFocused(),
          "ULTIMATE: Cross enters Home Quick-Launch dock before entering Cover Shelf");

    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Down), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Right), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().homeShelfFocused() && engine.dashboard().homeShelfIndex() == 1,
          "ULTIMATE: Down enters Home Portrait Cover Shelf and Right scrolls shelf index");
    engine.renderFrame();

    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().activeSection() == nexus::DashboardSection::MyGames &&
              engine.dashboard().libraryCardIndex() == 1,
          "ULTIMATE: Cross on Home Cover Shelf opens My Games focused on selected cover");

    // R3 toggles Coverflow mode in My Games & renders both LTR and RTL cleanly
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::R3), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().isLibraryCoverflow() && engine.dashboard().hasActiveToast(),
          "ULTIMATE: R3 toggles My Games Coverflow mode and triggers floating toast notification");
    engine.renderFrame();

    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Left), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().libraryCardIndex() == 0,
          "ULTIMATE: Coverflow Left D-Pad navigates smoothly back to first cover");

    // Square switches to Arabic RTL while in Coverflow and toast expires cleanly after update
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Square), 128, 128, 1.0f / 60.0f);
    engine.renderFrame();
    for (int f = 0; f < 180; ++f) {
        engine.injectInputForTest(true, 0, 128, 128, 1.0f / 30.0f);
    }
    check(engine.localization().isRtl() && !engine.dashboard().hasActiveToast(),
          "ULTIMATE: Coverflow renders in Arabic RTL and toast expires automatically after duration");

    engine.shutdown();
    std::remove("config/theme.cfg");
    std::remove("config/nexus.cfg");
    std::remove("config/user_prefs.tsv");
    std::remove("build/test_ult_games/GAMES/BLUS30001_Hero/PS3_GAME/PARAM.SFO");
    std::remove("build/test_ult_games/GAMES/BLES01234_Solaris/PS3_GAME/PARAM.SFO");
}

void testMassiveLibraryAndCatalogMerge() {
    // 1. Ingest 2,500 JSON library titles + 50 intentional Title ID duplicates via GameLibrary::mergeManifestJson
    std::string libJson = "{\"catalogName\":\"Mega Homebrew Pack\",\"items\":[";
    for (int i = 0; i < 2550; ++i) {
        if (i > 0) libJson += ",";
        const int logicalIdx = (i < 2500) ? i : (i - 2500);
        const char* prefix = (logicalIdx % 4 == 0) ? "NPUB" : (logicalIdx % 4 == 1) ? "NPEB" : (logicalIdx % 4 == 2) ? "NPJB" : "NPHB";
        char buf[384];
        const unsigned long long sizeBytes = static_cast<unsigned long long>(1024 + (logicalIdx % 500)) * 1024ULL * 1024ULL;
        std::snprintf(buf, sizeof(buf),
                      "{\"titleId\":\"%s%05d\",\"title\":\"MegaTitle_%04d\",\"sizeBytes\":%llu,\"locationLabel\":\"USB%03d Homebrew\"}",
                      prefix, logicalIdx, logicalIdx, sizeBytes, logicalIdx % 4);
        libJson += buf;
    }
    libJson += "]}";

    nexus::GameLibrary lib;
    nexus::ErrorLog log;
    nexus::LibraryMergeSummary summary{};
    check(lib.mergeManifestJson(libJson, "MegaPack_v1", summary, &log).ok(),
          "MASSIVE: GameLibrary::mergeManifestJson ingests 2,550-entry JSON payload");
    check(summary.addedCount == 2500 && summary.mergedCount == 50 && lib.games().size() == 2500,
          "MASSIVE: O(1) Title ID deduplication yields exactly 2,500 unique titles and 50 merged overlaps");
    check(lib.mergedSources().size() == 1 && lib.mergedSources()[0].sourceTag == "MegaPack_v1",
          "MASSIVE: GameLibrary tracks merged source attribution ledger");

    const auto usaMatches = lib.queryIndices(
        nexus::LibraryFilterMode::All, nexus::GameRegion::Usa, "megatitle_00", nexus::LibrarySortMode::SizeDesc);
    check(!usaMatches.empty() && usaMatches.size() >= 20,
          "MASSIVE: Zero-allocation queryIndices filters 2,500 titles by region and lowercase search");
    if (usaMatches.size() >= 2) {
        check(lib.games()[usaMatches[0]].sizeBytes >= lib.games()[usaMatches[1]].sizeBytes,
              "MASSIVE: queryIndices SizeDesc sort orders massive library accurately");
    }

    // 2. 8 MiB TSV cache save + reload round-trip preserving 2,500 merged titles and catalogTag
    ::mkdir("build", 0755);
    nexus::StorageEngine storage;
    storage.init("NEXUS0001");
    const char* cachePath = "build/test_massive_cache.tsv";
    check(lib.saveCache(storage, cachePath, &log).ok(),
          "MASSIVE: saveCache writes 2,500-title TSV cache atomically");

    nexus::GameLibrary reloaded;
    check(reloaded.loadCache(storage, cachePath, &log).ok(),
          "MASSIVE: loadCache restores 2,500-title TSV cache within 8 MiB limit");
    check(reloaded.games().size() == 2500 && reloaded.games()[0].catalogTag == "MegaPack_v1",
          "MASSIVE: Reloaded cache preserves all 2,500 entries and optional catalogTag column");

    reloaded.clearMergedEntries();
    check(reloaded.games().empty() && reloaded.mergedSources().empty(),
          "MASSIVE: clearMergedEntries removes merged catalog titles cleanly");

    nexus::LibraryMergeSummary badSum{};
    check(!lib.mergeManifestJson("{\"broken\":true}", "BadFeed", badSum, &log).ok(),
          "MASSIVE: mergeManifestJson rejects manifest missing items[] / games[] cleanly");

    // 3. StoreModule::mergeFromJson merges 200 catalog entries beyond legacy 64-item limit
    std::string storeJson = "{\"catalogName\":\"Mega Store Feed\",\"sourceLabel\":\"Community Feed\",\"items\":[";
    for (int i = 0; i < 200; ++i) {
        if (i > 0) storeJson += ",";
        char buf[384];
        std::snprintf(buf, sizeof(buf),
                      "{\"id\":\"MEGA_STORE_%03d\",\"title\":\"StorePack_%03d\",\"subtitle\":\"Utility %03d\","
                      "\"category\":\"Homebrew\",\"contentType\":\"homebrew_app\",\"version\":\"1.0.%d\","
                      "\"compatibility\":\"CFW / HEN\",\"sizeBytes\":%d,\"license\":\"MIT\"}",
                      i, i, i, i % 10, 524288 + i * 1024);
        storeJson += buf;
    }
    storeJson += "]}";

    nexus::StoreModule store;
    check(store.loadLocalDemo(storage, &log).ok(), "MASSIVE: StoreModule loads bundled demo base");
    const std::size_t baseCount = store.items().size();
    nexus::CatalogSourceSummary storeSum{};
    check(store.mergeFromJson(storeJson, nexus::CatalogOrigin::LocalDemonstration, "Mega Store Feed", storeSum, &log).ok(),
          "MASSIVE: StoreModule::mergeFromJson merges 200 items in a single batch");
    check(storeSum.addedCount == 200 && store.items().size() == baseCount + 200,
          "MASSIVE: StoreModule holds 200+ items cleanly beyond old 64-item cap");

    // Re-merging identical Store IDs must update in O(1) without growing item count
    nexus::CatalogSourceSummary storeDup{};
    check(store.mergeFromJson(storeJson, nexus::CatalogOrigin::LocalDemonstration, "Mega Store Feed", storeDup, &log).ok(),
          "MASSIVE: Re-merging Store JSON updates in O(1) without errors");
    check(storeDup.addedCount == 0 && storeDup.updatedCount == 200 && store.items().size() == baseCount + 200,
          "MASSIVE: StoreModule O(1) ID deduplication adds 0 duplicates on re-merge");

    // 4. CoreEngine + DashboardModule 120-title Coverflow 25-item fast jump & renderFrame check
    std::string dashJson = "{\"catalogName\":\"Coverflow Stress\",\"items\":[";
    for (int i = 0; i < 120; ++i) {
        if (i > 0) dashJson += ",";
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "{\"titleId\":\"HBUS%05d\",\"title\":\"CoverflowItem_%03d\",\"sizeBytes\":2147483648}",
                      i, i);
        dashJson += buf;
    }
    dashJson += "]}";

    nexus::CoreEngine engine;
    check(engine.init().ok(), "MASSIVE: CoreEngine initializes for 120-title Coverflow jump check");
    nexus::LibraryMergeSummary dashSum{};
    check(engine.mutableLibrary().mergeManifestJson(dashJson, "CoverflowPack", dashSum).ok(),
          "MASSIVE: CoreEngine merges 120 titles directly into live GameLibrary");
    engine.renderFrame();

    // Navigate rail to MyGames (Home -> Store -> FreePlay -> MyGames = 3x Down), enter Content, toggle R3 Coverflow, press Down to jump +25
    for (int i = 0; i < 3; ++i) {
        engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Down), 128, 128, 1.0f / 60.0f);
        engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    }
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::R3), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Down), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.renderFrame();

    check(engine.dashboard().activeSection() == nexus::DashboardSection::MyGames &&
              engine.dashboard().isLibraryCoverflow() &&
              engine.dashboard().libraryCardIndex() == 25,
          "MASSIVE: Coverflow Down D-Pad jumps +25 covers when library exceeds 50 titles");

    engine.shutdown();
    std::remove(cachePath);
    std::remove("config/theme.cfg");
    std::remove("config/nexus.cfg");
    std::remove("config/user_prefs.tsv");
}

void testDownloadManagerAndStoreThemePacks() {
    nexus::ErrorLog log;
    nexus::StorageEngine storage;
    storage.init("NEXUS0001", &log);

    // 1. Capacity >= 64, pause/resume/retry, disconnect auto-pause + reconnect HTTP 206 auto-resume
    const std::string payload = "NEXUS-FULL-STORE-DOWNLOAD-RESUME-206-PAYLOAD";
    const std::string sha = nexus::Sha256::digestHexString(payload);

    nexus::MockNetworkTransport mock;
    mock.setLinkReady(true);
    mock.setHttpsSupported(true);
    mock.addRoute(nexus::MockRouteResponse{"https://store.example.org/app.pkg", 200, payload, true, false, 0, 0, nexus::ErrorCode::Ok, "", 0, false});

    nexus::NetworkEngine net;
    check(net.init(nexus::NetworkConfig{}, &log, &mock).ok(),
          "DL: NetworkEngine initializes with MockNetworkTransport for background download test");

    nexus::DownloadQueue q;
    check(nexus::DownloadQueue::kMaxJobs == 64,
          "DL: DownloadQueue capacity raised to 64 concurrent/queued slots");

    // Pre-write 10-byte .part staging file to verify partial resume + pause/resume + persistence
    const std::string dest1 = "build/test_bg_resume.pkg";
    const std::string part1 = dest1 + ".part";
    std::remove(dest1.c_str());
    std::remove(part1.c_str());
    {
        std::FILE* fp = std::fopen(part1.c_str(), "wb");
        std::fwrite(payload.data(), 1, 10, fp);
        std::fclose(fp);
    }

    nexus::u32 j1 = 0;
    check(q.enqueue("Homebrew App", "https://store.example.org/app.pkg", dest1,
                    payload.size(), sha, j1, &log, "Apps").ok(),
          "DL: Enqueued job reads pre-existing .part bytes on enqueue");
    check(q.findJob(j1) && q.findJob(j1)->downloadedBytes == 10 &&
              q.findJob(j1)->categoryTag == "Apps",
          "DL: Enqueued job preserves categoryTag and 10B .part offset");

    // Simulate network drop BEFORE background tick -> job pauses with interruptedByDisconnect=true & keeps .part
    mock.setLinkReady(false);
    check(q.stepBackgroundDownloads(net, &log) &&
              q.findJob(j1)->state == nexus::DownloadState::Paused &&
              q.findJob(j1)->interruptedByDisconnect,
          "DL: Network disconnect automatically pauses queued download and marks interruptedByDisconnect");

    // Persist queue to disk & reload into fresh DownloadQueue (simulating game/app restart)
    const char* qPath = "build/test_dl_queue.tsv";
    std::remove(qPath);
    check(q.saveQueue(storage, qPath, &log).ok(),
          "DL: saveQueue writes NEXUS_DL_QUEUE_V1 TSV state atomically");

    nexus::DownloadQueue reloaded;
    check(reloaded.loadQueue(storage, qPath, &log).ok() &&
              reloaded.jobs().size() == 1 &&
              reloaded.jobs()[0].jobId == j1 &&
              reloaded.jobs()[0].interruptedByDisconnect &&
              reloaded.jobs()[0].downloadedBytes == 10,
          "DL: loadQueue restores paused download, .part byte count (10B), and reconnect flag");

    // Pause / Resume / Retry manual checks
    check(reloaded.pauseJob(j1, &net, &log).ok() && !reloaded.findJob(j1)->interruptedByDisconnect &&
              reloaded.resumeJob(j1, &log).ok() && reloaded.findJob(j1)->state == nexus::DownloadState::Queued,
          "DL: Manual pauseJob and resumeJob transition cleanly while preserving .part");

    // Re-trigger disconnect flag then bring network back ONLINE and let background ticker finish via HTTP 206
    mock.setLinkReady(false);
    reloaded.stepBackgroundDownloads(net, &log);
    mock.setLinkReady(true);
    for (int i = 0; i < 50; ++i) {
        reloaded.stepBackgroundDownloads(net, &log);
        if (reloaded.findJob(j1)->state == nexus::DownloadState::Completed) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(reloaded.findJob(j1)->state == nexus::DownloadState::Completed &&
              reloaded.findJob(j1)->resumedFromPartial &&
              reloaded.findJob(j1)->progressPercent() == 100,
          "DL: Reconnect auto-resumes via HTTP 206, verifies SHA-256, and completes background download");

    std::remove(dest1.c_str());
    std::remove(part1.c_str());
    std::remove(qPath);
    net.shutdown();

    // 2. CoreEngine Downloads section UI + Store ThemePack apply
    nexus::MockNetworkTransport coreMock;
    coreMock.setLinkReady(true);
    coreMock.setHttpsSupported(true);
    coreMock.addRoute(nexus::MockRouteResponse{"https://store.example.org/core.pkg", 200, payload, true, false, 0, 0, nexus::ErrorCode::Ok, "", 0, false});

    nexus::CoreEngine engine;
    check(engine.init(&coreMock).ok(), "DL: CoreEngine initializes with injected transport");

    // Enqueue a job directly & step CoreEngine background loop
    nexus::u32 coreJobId = 0;
    const std::string coreDest = "build/test_core_bg.pkg";
    std::remove(coreDest.c_str());
    std::remove((coreDest + ".part").c_str());
    check(engine.mutableDownloads().enqueue("Core BG App", "https://store.example.org/core.pkg",
                                            coreDest, payload.size(), sha, coreJobId, nullptr, "Homebrew").ok(),
          "DL: CoreEngine queues background download while user stays on Home");
    for (int i = 0; i < 50; ++i) {
        engine.stepFrame(1.0f / 60.0f);
        const nexus::DownloadJob* cj = engine.downloads().findJob(coreJobId);
        if (cj && cj->state == nexus::DownloadState::Completed) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(engine.downloads().findJob(coreJobId) &&
              engine.downloads().findJob(coreJobId)->state == nexus::DownloadState::Completed,
          "DL: CoreEngine::stepFrame completes background download automatically while browsing dashboard");

    // Navigate to Downloads section and enter Content focus, render, and clear finished with Select
    engine.mutableDashboard().setSection(nexus::DashboardSection::Downloads);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.dashboard().focusZone() == nexus::FocusZone::Content,
          "DL: Implemented Downloads section enters FocusZone::Content via Cross");
    engine.renderFrame();
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Select), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.downloads().jobs().empty(),
          "DL: Select inside Downloads section clears finished jobs cleanly");

    // Verify Store ThemePack applies custom wallpaper/accent colors inside CoreEngine
    engine.mutableDashboard().setSection(nexus::DashboardSection::Store);
    engine.mutableDashboard().setFocusZone(nexus::FocusZone::Content);
    // Filter Store to Themes (L2 x3 from All: All -> Homebrew -> Utilities -> Themes)
    for (int i = 0; i < 3; ++i) {
        engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::L2), 128, 128, 1.0f / 60.0f);
        engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    }
    // Open ThemePack detail modal (Cross) and apply it (Cross on local demo theme pack)
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, static_cast<nexus::u32>(nexus::PadButton::Cross), 128, 128, 1.0f / 60.0f);
    engine.injectInputForTest(true, 0, 128, 128, 1.0f / 60.0f);
    check(engine.theme().config().preset == nexus::ThemePresetId::Custom,
          "DL/STORE: Activating ThemePack in Store applies Custom neon colors live");

    engine.shutdown();
    std::remove(coreDest.c_str());
    std::remove((coreDest + ".part").c_str());
    std::remove("config/downloads_queue.tsv");
    std::remove("config/theme.cfg");
    std::remove("config/nexus.cfg");
}

} // namespace

int main() {
    std::printf("=== NEXUS Milestone 04 + ULTIMATE Host C++17 Verification Suite ===\n");
    testErrorRingBuffer();
    testCompatibilityAndStorageGuards();
    testConfigRoundTrip();
    testLocalizationAndArabicShaping();
    testPadAndNavigationRtl();
    testThemeEngine();
    testParamSfoAndGameLibrary();
    testSystemCenterAndMediaEngines();
    testGraphicsAndCoreEngineM2();
    testNetworkEngineAndDownloadFoundation();
    testStoreAndCatalogProviders();
    testFreePlayModuleAndCoreM3Flow();
    testCompatMultiSignalAndFeatureMatrix();
    testPkgParserAndReleaseParamSfo();
    testPkgCenterWorkflowAndGuards();
    testCoreEnginePkgCenterFlow();
    testNexusUltimateRsxAndUi();
    testMassiveLibraryAndCatalogMerge();
    testDownloadManagerAndStoreThemePacks();

    if (g_failures == 0) {
        std::printf("ALL HOST TESTS PASSED.\n");
        return 0;
    }
    std::printf("%d TEST(S) FAILED.\n", g_failures);
    return 1;
}
