#pragma once

#include "../core/nexus_types.hpp"
#include "../font/font_engine.hpp"
#include "../graphics/graphics_engine.hpp"
#include "../theme/theme_engine.hpp"
#include <array>
#include <string>

namespace nexus {

enum class IconId : u8 {
    Home = 0,
    Store,
    FreePlay,
    Library,
    Downloads,
    Pkg,
    Disc,
    Files,
    System,
    Settings,
    Network,
    Storage,
    User,
    Star,
    Clock,
    Shield,
    Gamepad
};

struct UiParticle {
    float x;
    float y;
    float vx;
    float vy;
    i32 radius;
    u8 alpha;
};

class UiRenderer {
public:
    static constexpr std::size_t kParticleCount = 24;

    UiRenderer() noexcept;

    void updateAnimation(float dtSeconds, u32 displayW, u32 displayH, const ThemeConfig& theme) noexcept;
    void drawParticles(GraphicsEngine& gfx, const ThemeConfig& theme) const noexcept;

    void drawIcon(GraphicsEngine& gfx, Rect bounds, IconId id, Color color) const noexcept;
    void drawNexusLogo(GraphicsEngine& gfx, Rect bounds, const ThemeConfig& theme) const noexcept;

    void drawBadge(GraphicsEngine& gfx, FontEngine& font, Rect bounds,
                   const std::string& labelUtf8, Color bg, Color border, Color textCol,
                   bool rtl) const noexcept;

    void drawProgressBar(GraphicsEngine& gfx, Rect bounds, u8 percent,
                         Color fill, Color track, Color border) const noexcept;

    void drawButtonHint(GraphicsEngine& gfx, FontEngine& font, i32 x, i32 y,
                        const char* btnGlyph, const std::string& labelUtf8,
                        Color btnColor, Color textColor, bool rtl) const noexcept;

    float pulsePhase() const noexcept { return m_pulsePhase; }
    u8 animatedFocusAlpha(u8 baseAlpha = 140) const noexcept;

private:
    std::array<UiParticle, kParticleCount> m_particles{};
    bool m_particlesSeeded{false};
    float m_pulsePhase{0.0f};
};

} // namespace nexus
