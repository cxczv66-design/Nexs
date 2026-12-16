#include "theme_engine.hpp"
#include "../core/nexus_error.hpp"
#include "../graphics/graphics_engine.hpp"
#include "../storage/storage_engine.hpp"

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace nexus {

namespace {

constexpr Color kPaletteSwatches[] = {
    Color{0, 212, 255, 255},   // Electric Blue
    Color{168, 85, 247, 255},  // Cyberpunk Purple
    Color{56, 189, 248, 255},  // PS5 Ice Blue
    Color{244, 63, 94, 255},   // Neon Crimson
    Color{34, 211, 238, 255},  // Cyan Pulse
    Color{236, 72, 153, 255},  // Neon Magenta
    Color{16, 185, 129, 255},  // Emerald Matrix
    Color{245, 158, 11, 255}   // Amber Gold
};

std::string trimLine(const std::string& s) {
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

u8 clampU8(i32 v, i32 lo, i32 hi) noexcept {
    if (v < lo) return static_cast<u8>(lo);
    if (v > hi) return static_cast<u8>(hi);
    return static_cast<u8>(v);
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

bool parseHexRgb(const std::string& hex, Color& out) noexcept {
    std::string clean = hex;
    if (!clean.empty() && clean[0] == '#') {
        clean = clean.substr(1);
    }
    if (clean.size() != 6) return false;
    char* endPtr = nullptr;
    const unsigned long val = std::strtoul(clean.c_str(), &endPtr, 16);
    if (!endPtr || *endPtr != '\0') return false;
    out.r = static_cast<u8>((val >> 16) & 0xFFu);
    out.g = static_cast<u8>((val >> 8) & 0xFFu);
    out.b = static_cast<u8>(val & 0xFFu);
    out.a = 255;
    return true;
}

std::string formatHexRgb(Color c) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", c.r, c.g, c.b);
    return std::string(buf);
}

std::size_t findClosestSwatch(Color c) noexcept {
    std::size_t bestIdx = 0;
    i32 bestDist = 1000000;
    const std::size_t n = sizeof(kPaletteSwatches) / sizeof(kPaletteSwatches[0]);
    for (std::size_t i = 0; i < n; ++i) {
        const i32 dr = static_cast<i32>(c.r) - kPaletteSwatches[i].r;
        const i32 dg = static_cast<i32>(c.g) - kPaletteSwatches[i].g;
        const i32 db = static_cast<i32>(c.b) - kPaletteSwatches[i].b;
        const i32 d = dr * dr + dg * dg + db * db;
        if (d < bestDist) {
            bestDist = d;
            bestIdx = i;
        }
    }
    return bestIdx;
}

} // namespace

void ThemeEngine::resetToRecoveryDefault() noexcept {
    m_config = ThemeConfig{};
    applyPreset(ThemePresetId::NexusBlue);
    m_config.animationIntensity = 75;
    m_config.brightnessPercent = 100;
    m_config.uiSfxEnabled = true;
}

void ThemeEngine::applyBackgroundStyle(BackgroundStyle style) noexcept {
    m_config.backgroundStyle = style;
    if (style == BackgroundStyle::DeepCarbon) {
        m_config.bgTop = Color{6, 7, 11, 255};
        m_config.bgBottom = Color{12, 14, 22, 255};
    } else if (style == BackgroundStyle::MidnightGrid) {
        m_config.bgTop = Color{6, 8, 18, 255};
        m_config.bgBottom = Color{18, 14, 40, 255};
    } else {
        m_config.bgTop = Color{5, 7, 14, 255};
        m_config.bgBottom = Color{16, 17, 38, 255};
    }
}

void ThemeEngine::applyPreset(ThemePresetId id) noexcept {
    const u8 anim = m_config.animationIntensity;
    const u8 bright = m_config.brightnessPercent;
    const bool sfx = m_config.uiSfxEnabled;

    m_config.preset = id;
    switch (id) {
        case ThemePresetId::NexusBlue:
            m_config.primary = Color{0, 212, 255, 255};
            m_config.secondary = Color{139, 92, 246, 255};
            m_config.bgTop = Color{5, 8, 20, 255};
            m_config.bgBottom = Color{14, 15, 36, 255};
            m_config.panelBg = Color{12, 18, 36, 224};
            m_config.panelActiveBg = Color{20, 32, 64, 242};
            m_config.borderDim = Color{48, 70, 124, 185};
            m_config.textPrimary = Color{244, 248, 255, 255};
            m_config.textMuted = Color{150, 170, 210, 255};
            m_config.backgroundStyle = BackgroundStyle::ObsidianGradient;
            break;

        case ThemePresetId::CyberpunkPurple:
            m_config.primary = Color{192, 82, 255, 255};
            m_config.secondary = Color{0, 224, 255, 255};
            m_config.bgTop = Color{10, 5, 20, 255};
            m_config.bgBottom = Color{28, 10, 44, 255};
            m_config.panelBg = Color{22, 12, 42, 224};
            m_config.panelActiveBg = Color{38, 18, 72, 242};
            m_config.borderDim = Color{104, 58, 152, 190};
            m_config.textPrimary = Color{248, 244, 255, 255};
            m_config.textMuted = Color{180, 156, 216, 255};
            m_config.backgroundStyle = BackgroundStyle::MidnightGrid;
            break;

        case ThemePresetId::Ps5Dark:
            m_config.primary = Color{96, 165, 250, 255};
            m_config.secondary = Color{226, 232, 240, 255};
            m_config.bgTop = Color{6, 8, 13, 255};
            m_config.bgBottom = Color{15, 21, 34, 255};
            m_config.panelBg = Color{16, 22, 34, 220};
            m_config.panelActiveBg = Color{28, 39, 58, 240};
            m_config.borderDim = Color{64, 82, 110, 180};
            m_config.textPrimary = Color{248, 250, 252, 255};
            m_config.textMuted = Color{148, 163, 184, 255};
            m_config.backgroundStyle = BackgroundStyle::DeepCarbon;
            break;

        case ThemePresetId::NeonRed:
            m_config.primary = Color{244, 63, 94, 255};
            m_config.secondary = Color{251, 146, 60, 255};
            m_config.bgTop = Color{14, 5, 9, 255};
            m_config.bgBottom = Color{32, 10, 18, 255};
            m_config.panelBg = Color{28, 12, 18, 224};
            m_config.panelActiveBg = Color{52, 18, 30, 240};
            m_config.borderDim = Color{136, 52, 74, 190};
            m_config.textPrimary = Color{255, 242, 245, 255};
            m_config.textMuted = Color{208, 152, 168, 255};
            m_config.backgroundStyle = BackgroundStyle::ObsidianGradient;
            break;

        case ThemePresetId::Custom:
        default:
            m_config.preset = ThemePresetId::Custom;
            break;
    }

    m_config.animationIntensity = anim;
    m_config.brightnessPercent = bright;
    m_config.uiSfxEnabled = sfx;
}

void ThemeEngine::setCustomColors(Color primary, Color secondary) noexcept {
    m_config.preset = ThemePresetId::Custom;
    primary.a = 255;
    secondary.a = 255;
    m_config.primary = primary;
    m_config.secondary = secondary;
}

void ThemeEngine::cyclePreset(i32 delta) noexcept {
    const i32 count = static_cast<i32>(ThemePresetId::Count);
    const i32 cur = static_cast<i32>(m_config.preset);
    const i32 next = ((cur + delta) % count + count) % count;
    applyPreset(static_cast<ThemePresetId>(next));
}

void ThemeEngine::cycleBackgroundStyle(i32 delta) noexcept {
    const i32 count = static_cast<i32>(BackgroundStyle::Count);
    const i32 cur = static_cast<i32>(m_config.backgroundStyle);
    const i32 next = ((cur + delta) % count + count) % count;
    applyBackgroundStyle(static_cast<BackgroundStyle>(next));
}

void ThemeEngine::cyclePrimaryColor(i32 delta) noexcept {
    const std::size_t n = presetColorCount();
    const std::size_t cur = findClosestSwatch(m_config.primary);
    const i32 next = ((static_cast<i32>(cur) + delta) % static_cast<i32>(n) + static_cast<i32>(n)) %
                     static_cast<i32>(n);
    setCustomColors(kPaletteSwatches[next], m_config.secondary);
}

void ThemeEngine::cycleSecondaryColor(i32 delta) noexcept {
    const std::size_t n = presetColorCount();
    const std::size_t cur = findClosestSwatch(m_config.secondary);
    const i32 next = ((static_cast<i32>(cur) + delta) % static_cast<i32>(n) + static_cast<i32>(n)) %
                     static_cast<i32>(n);
    setCustomColors(m_config.primary, kPaletteSwatches[next]);
}

void ThemeEngine::adjustAnimationIntensity(i32 delta) noexcept {
    m_config.animationIntensity = clampU8(static_cast<i32>(m_config.animationIntensity) + delta, 0, 100);
}

void ThemeEngine::adjustBrightness(i32 delta) noexcept {
    m_config.brightnessPercent = clampU8(static_cast<i32>(m_config.brightnessPercent) + delta, 50, 100);
}

Color ThemeEngine::scaled(Color c) const noexcept {
    return GraphicsEngine::scaleColorBrightness(c, m_config.brightnessPercent);
}

bool ThemeEngine::parseFromString(const std::string& text) noexcept {
    std::istringstream iss(text);
    std::string line;
    ThemePresetId parsedPreset = ThemePresetId::NexusBlue;
    Color customPrimary = m_config.primary;
    Color customSecondary = m_config.secondary;
    bool hasPrimary = false;
    bool hasSecondary = false;
    BackgroundStyle bgStyle = BackgroundStyle::ObsidianGradient;
    bool hasBgStyle = false;
    u8 anim = 75;
    u8 bright = 100;
    bool sfx = true;
    std::size_t validPairs = 0;

    while (std::getline(iss, line)) {
        const std::string cleaned = trimLine(line);
        if (cleaned.empty() || cleaned[0] == '#') continue;
        const std::size_t eq = cleaned.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trimLine(cleaned.substr(0, eq));
        const std::string val = trimLine(cleaned.substr(eq + 1));

        if (key == "preset") {
            if (val == "nexus_blue") { parsedPreset = ThemePresetId::NexusBlue; ++validPairs; }
            else if (val == "cyberpunk_purple") { parsedPreset = ThemePresetId::CyberpunkPurple; ++validPairs; }
            else if (val == "ps5_dark") { parsedPreset = ThemePresetId::Ps5Dark; ++validPairs; }
            else if (val == "neon_red") { parsedPreset = ThemePresetId::NeonRed; ++validPairs; }
            else if (val == "custom") { parsedPreset = ThemePresetId::Custom; ++validPairs; }
        } else if (key == "primary_color") {
            if (parseHexRgb(val, customPrimary)) {
                hasPrimary = true;
                ++validPairs;
            }
        } else if (key == "secondary_color") {
            if (parseHexRgb(val, customSecondary)) {
                hasSecondary = true;
                ++validPairs;
            }
        } else if (key == "background_style") {
            if (val == "obsidian_gradient") { bgStyle = BackgroundStyle::ObsidianGradient; hasBgStyle = true; ++validPairs; }
            else if (val == "deep_carbon") { bgStyle = BackgroundStyle::DeepCarbon; hasBgStyle = true; ++validPairs; }
            else if (val == "midnight_grid") { bgStyle = BackgroundStyle::MidnightGrid; hasBgStyle = true; ++validPairs; }
        } else if (key == "animation_intensity") {
            i32 v = 0;
            if (parseStrictInt(val, v)) {
                anim = clampU8(v, 0, 100);
                ++validPairs;
            }
        } else if (key == "brightness_percent") {
            i32 v = 0;
            if (parseStrictInt(val, v)) {
                bright = clampU8(v, 50, 100);
                ++validPairs;
            }
        } else if (key == "ui_sfx") {
            if (val == "1" || val == "true") { sfx = true; ++validPairs; }
            else if (val == "0" || val == "false") { sfx = false; ++validPairs; }
        }
    }

    if (validPairs == 0) {
        resetToRecoveryDefault();
        return false;
    }

    applyPreset(parsedPreset);
    if (parsedPreset == ThemePresetId::Custom) {
        if (hasPrimary) m_config.primary = customPrimary;
        if (hasSecondary) m_config.secondary = customSecondary;
    }
    if (hasBgStyle) {
        applyBackgroundStyle(bgStyle);
    }
    m_config.animationIntensity = anim;
    m_config.brightnessPercent = bright;
    m_config.uiSfxEnabled = sfx;
    return true;
}

std::string ThemeEngine::serializeToString() const {
    const char* presetName = "nexus_blue";
    if (m_config.preset == ThemePresetId::CyberpunkPurple) presetName = "cyberpunk_purple";
    else if (m_config.preset == ThemePresetId::Ps5Dark) presetName = "ps5_dark";
    else if (m_config.preset == ThemePresetId::NeonRed) presetName = "neon_red";
    else if (m_config.preset == ThemePresetId::Custom) presetName = "custom";

    const char* bgName = "obsidian_gradient";
    if (m_config.backgroundStyle == BackgroundStyle::DeepCarbon) bgName = "deep_carbon";
    else if (m_config.backgroundStyle == BackgroundStyle::MidnightGrid) bgName = "midnight_grid";

    std::ostringstream oss;
    oss << "# NEXUS Theme Configuration\n";
    oss << "preset=" << presetName << "\n";
    oss << "primary_color=" << formatHexRgb(m_config.primary) << "\n";
    oss << "secondary_color=" << formatHexRgb(m_config.secondary) << "\n";
    oss << "background_style=" << bgName << "\n";
    oss << "animation_intensity=" << static_cast<int>(m_config.animationIntensity) << "\n";
    oss << "brightness_percent=" << static_cast<int>(m_config.brightnessPercent) << "\n";
    oss << "ui_sfx=" << (m_config.uiSfxEnabled ? 1 : 0) << "\n";
    return oss.str();
}

Result ThemeEngine::load(const StorageEngine& storage, const char* path, ErrorLog* log) {
    std::string raw;
    const Result r = storage.readTextFile(path, raw, StorageEngine::kMaxConfigFileBytes, log);
    if (!r.ok()) {
        resetToRecoveryDefault();
        return r;
    }
    if (!parseFromString(raw)) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::ParseError, "theme",
                      "Corrupted theme.cfg; restored recovery default theme.");
        }
        return Result::fail(ErrorCode::ParseError);
    }
    return Result::success();
}

Result ThemeEngine::save(const StorageEngine& storage, const char* path, ErrorLog* log) const {
    return storage.writeTextFileAtomic(path, serializeToString(), false, log);
}

const char* ThemeEngine::presetLocKey(ThemePresetId id) noexcept {
    switch (id) {
        case ThemePresetId::NexusBlue: return "theme.preset_nexus_blue";
        case ThemePresetId::CyberpunkPurple: return "theme.preset_cyberpunk_purple";
        case ThemePresetId::Ps5Dark: return "theme.preset_ps5_dark";
        case ThemePresetId::NeonRed: return "theme.preset_neon_red";
        case ThemePresetId::Custom:
        default: return "theme.preset_custom";
    }
}

const char* ThemeEngine::backgroundLocKey(BackgroundStyle style) noexcept {
    switch (style) {
        case BackgroundStyle::DeepCarbon: return "theme.bg_carbon";
        case BackgroundStyle::MidnightGrid: return "theme.bg_grid";
        case BackgroundStyle::ObsidianGradient:
        default: return "theme.bg_obsidian";
    }
}

Color ThemeEngine::presetColorAt(std::size_t idx) noexcept {
    const std::size_t n = presetColorCount();
    return kPaletteSwatches[idx % n];
}

std::size_t ThemeEngine::presetColorCount() noexcept {
    return sizeof(kPaletteSwatches) / sizeof(kPaletteSwatches[0]);
}

} // namespace nexus
