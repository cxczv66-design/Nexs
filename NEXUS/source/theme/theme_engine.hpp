#pragma once

#include "../core/nexus_types.hpp"
#include <string>

namespace nexus {

class StorageEngine;
class ErrorLog;

enum class ThemePresetId : u8 {
    NexusBlue = 0,
    CyberpunkPurple = 1,
    Ps5Dark = 2,
    NeonRed = 3,
    Custom = 4,
    Count = 5
};

enum class BackgroundStyle : u8 {
    ObsidianGradient = 0,
    DeepCarbon = 1,
    MidnightGrid = 2,
    Count = 3
};

struct ThemeConfig {
    ThemePresetId preset{ThemePresetId::NexusBlue};
    Color primary{0, 212, 255, 255};
    Color secondary{168, 85, 247, 255};
    Color bgTop{5, 7, 14, 255};
    Color bgBottom{16, 17, 38, 255};
    Color panelBg{14, 20, 38, 218};
    Color panelActiveBg{20, 34, 66, 238};
    Color borderDim{52, 74, 128, 190};
    Color textPrimary{242, 246, 255, 255};
    Color textMuted{148, 168, 204, 255};
    BackgroundStyle backgroundStyle{BackgroundStyle::ObsidianGradient};
    u8 animationIntensity{75}; // 0..100
    u8 brightnessPercent{100}; // 50..100
    bool uiSfxEnabled{true};
};

class ThemeEngine {
public:
    ThemeEngine() noexcept { resetToRecoveryDefault(); }

    const ThemeConfig& config() const noexcept { return m_config; }
    ThemeConfig& mutableConfig() noexcept { return m_config; }

    void applyPreset(ThemePresetId id) noexcept;
    void resetToRecoveryDefault() noexcept;

    void setCustomColors(Color primary, Color secondary) noexcept;
    void cyclePreset(i32 delta) noexcept;
    void cycleBackgroundStyle(i32 delta) noexcept;
    void cyclePrimaryColor(i32 delta) noexcept;
    void cycleSecondaryColor(i32 delta) noexcept;
    void adjustAnimationIntensity(i32 delta) noexcept;
    void adjustBrightness(i32 delta) noexcept;
    void toggleUiSfx() noexcept { m_config.uiSfxEnabled = !m_config.uiSfxEnabled; }

    Result load(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr);
    Result save(const StorageEngine& storage, const char* path, ErrorLog* log = nullptr) const;

    bool parseFromString(const std::string& text) noexcept;
    std::string serializeToString() const;

    Color scaled(Color c) const noexcept;
    static const char* presetLocKey(ThemePresetId id) noexcept;
    static const char* backgroundLocKey(BackgroundStyle style) noexcept;
    static Color presetColorAt(std::size_t idx) noexcept;
    static std::size_t presetColorCount() noexcept;

private:
    void applyBackgroundStyle(BackgroundStyle style) noexcept;
    ThemeConfig m_config{};
};

} // namespace nexus
