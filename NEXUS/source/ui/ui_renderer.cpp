#include "ui_renderer.hpp"
#include <algorithm>
#include <cmath>

namespace nexus {

UiRenderer::UiRenderer() noexcept {
    for (std::size_t i = 0; i < kParticleCount; ++i) {
        const float fx = static_cast<float>((i * 197 + 43) % 1000) / 1000.0f;
        const float fy = static_cast<float>((i * 313 + 71) % 1000) / 1000.0f;
        m_particles[i] = UiParticle{
            fx * 1920.0f,
            fy * 1080.0f,
            (i % 2 == 0 ? 1.0f : -1.0f) * (8.0f + static_cast<float>(i % 5) * 3.0f),
            -(10.0f + static_cast<float>(i % 4) * 4.0f),
            (i % 3 == 0) ? 2 : 1,
            static_cast<u8>(28 + (i * 11) % 52)
        };
    }
    m_particlesSeeded = true;
}

void UiRenderer::updateAnimation(float dtSeconds, u32 displayW, u32 displayH, const ThemeConfig& theme) noexcept {
    if (dtSeconds < 0.0f) dtSeconds = 0.0f;
    if (dtSeconds > 0.1f) dtSeconds = 0.1f;

    const float scale = static_cast<float>(theme.animationIntensity) / 100.0f;
    m_pulsePhase += dtSeconds * (2.6f * scale);
    if (m_pulsePhase > 6.2831853f) {
        m_pulsePhase -= 6.2831853f;
    }

    if (theme.animationIntensity == 0 || !m_particlesSeeded || displayW == 0 || displayH == 0) {
        return;
    }

    const float w = static_cast<float>(displayW);
    const float h = static_cast<float>(displayH);
    for (auto& p : m_particles) {
        p.x += p.vx * dtSeconds * scale;
        p.y += p.vy * dtSeconds * scale;
        if (p.x < 0.0f) p.x += w;
        if (p.x >= w) p.x -= w;
        if (p.y < 0.0f) p.y += h;
        if (p.y >= h) p.y -= h;
    }
}

u8 UiRenderer::animatedFocusAlpha(u8 baseAlpha) const noexcept {
    const float wave = 0.5f + 0.5f * std::sin(m_pulsePhase);
    const i32 out = static_cast<i32>(baseAlpha) + static_cast<i32>((wave - 0.5f) * 60.0f);
    return static_cast<u8>(std::max<i32>(50, std::min<i32>(255, out)));
}

void UiRenderer::drawParticles(GraphicsEngine& gfx, const ThemeConfig& theme) const noexcept {
    if (theme.animationIntensity == 0) return;
    const std::size_t activeCount = (kParticleCount * theme.animationIntensity) / 100u;
    const u32 w = gfx.display().width;
    const u32 h = gfx.display().height;
    if (w == 0 || h == 0) return;

    for (std::size_t i = 0; i < activeCount; ++i) {
        const UiParticle& p = m_particles[i];
        const i32 px = static_cast<i32>(p.x) % static_cast<i32>(w);
        const i32 py = static_cast<i32>(p.y) % static_cast<i32>(h);
        const Color base = (i % 2 == 0) ? theme.primary : theme.secondary;
        const Color col{base.r, base.g, base.b, p.alpha};
        gfx.fillCircle(px, py, p.radius, GraphicsEngine::scaleColorBrightness(col, theme.brightnessPercent));
    }
}

void UiRenderer::drawNexusLogo(GraphicsEngine& gfx, Rect bounds, const ThemeConfig& theme) const noexcept {
    const i32 s = std::min(bounds.w, bounds.h);
    const i32 x = bounds.x + (bounds.w - s) / 2;
    const i32 y = bounds.y + (bounds.h - s) / 2;
    const Color p = GraphicsEngine::scaleColorBrightness(theme.primary, theme.brightnessPercent);
    const Color q = GraphicsEngine::scaleColorBrightness(theme.secondary, theme.brightnessPercent);

    gfx.drawRoundedPanel(Rect{x, y, s, s}, 8, Color{12, 18, 36, 235}, p, false);
    const i32 pad = std::max<i32>(4, s / 5);
    const i32 bar = std::max<i32>(3, s / 8);
    // Stylized geometric "N" monogram
    gfx.fillRect(Rect{x + pad, y + pad, bar, s - 2 * pad}, p);
    gfx.fillRect(Rect{x + s - pad - bar, y + pad, bar, s - 2 * pad}, q);
    const i32 steps = std::max<i32>(4, s - 2 * pad - bar);
    for (i32 i = 0; i < steps; ++i) {
        const i32 dx = x + pad + (i * (s - 2 * pad - bar)) / steps;
        const i32 dy = y + pad + i;
        gfx.fillRect(Rect{dx, dy, bar, bar}, Color{240, 248, 255, 255});
    }
}

void UiRenderer::drawIcon(GraphicsEngine& gfx, Rect bounds, IconId id, Color color) const noexcept {
    const i32 s = std::min(bounds.w, bounds.h);
    if (s < 8) return;
    const i32 x = bounds.x + (bounds.w - s) / 2;
    const i32 y = bounds.y + (bounds.h - s) / 2;
    const i32 t = std::max<i32>(2, s / 8);

    switch (id) {
        case IconId::Home:
            gfx.fillRect(Rect{x + s / 4, y + s / 2, s / 2, s / 2 - 1}, color);
            gfx.fillRect(Rect{x + s / 8, y + s / 3, (s * 3) / 4, t + 1}, color);
            gfx.fillRect(Rect{x + s / 3, y + s / 6, s / 3, t + 1}, color);
            break;
        case IconId::Library:
            gfx.drawRectOutline(Rect{x + 2, y + 2, s / 2 - 3, s / 2 - 3}, t, color);
            gfx.drawRectOutline(Rect{x + s / 2 + 1, y + 2, s / 2 - 3, s / 2 - 3}, t, color);
            gfx.drawRectOutline(Rect{x + 2, y + s / 2 + 1, s / 2 - 3, s / 2 - 3}, t, color);
            gfx.fillRect(Rect{x + s / 2 + 1, y + s / 2 + 1, s / 2 - 3, s / 2 - 3}, color);
            break;
        case IconId::System:
            gfx.drawRectOutline(Rect{x + 2, y + 2, s - 4, s - 4}, t, color);
            gfx.fillRect(Rect{x + s / 3, y + s / 3, s / 3, s / 3}, color);
            break;
        case IconId::Settings:
            gfx.drawRoundedOutline(Rect{x + 2, y + 2, s - 4, s - 4}, s / 2, t, color);
            gfx.fillCircle(x + s / 2, y + s / 2, std::max<i32>(2, s / 6), color);
            break;
        case IconId::Store:
        case IconId::FreePlay:
            gfx.drawRectOutline(Rect{x + 2, y + s / 3, s - 4, (s * 2) / 3 - 4}, t, color);
            gfx.drawRectOutline(Rect{x + s / 3, y + 2, s / 3, s / 3}, t, color);
            break;
        case IconId::Downloads:
            gfx.fillRect(Rect{x + s / 2 - t / 2, y + 2, t, (s * 2) / 3}, color);
            gfx.fillRect(Rect{x + s / 4, y + (s * 2) / 3 - t, s / 2, t}, color);
            gfx.fillRect(Rect{x + 2, y + s - t - 2, s - 4, t}, color);
            break;
        case IconId::Pkg:
        case IconId::Files:
            gfx.drawRectOutline(Rect{x + 2, y + 3, s - 4, s - 6}, t, color);
            gfx.fillRect(Rect{x + 2, y + s / 3, s - 4, t}, color);
            break;
        case IconId::Disc:
            gfx.drawRoundedOutline(Rect{x + 2, y + 2, s - 4, s - 4}, s / 2, t, color);
            gfx.drawRoundedOutline(Rect{x + s / 3, y + s / 3, s / 3, s / 3}, s / 6, t, color);
            break;
        case IconId::Network:
            gfx.fillCircle(x + s / 2, y + s - 4, std::max<i32>(2, t), color);
            gfx.fillRect(Rect{x + s / 4, y + s / 2, s / 2, t}, color);
            gfx.fillRect(Rect{x + 2, y + s / 4, s - 4, t}, color);
            break;
        case IconId::Storage:
            gfx.drawRectOutline(Rect{x + 2, y + 4, s - 4, s - 8}, t, color);
            gfx.fillRect(Rect{x + s - 7, y + s / 2 - 1, 3, 3}, color);
            break;
        case IconId::User:
            gfx.fillCircle(x + s / 2, y + s / 3, std::max<i32>(3, s / 5), color);
            gfx.fillRoundedRect(Rect{x + s / 5, y + (s * 3) / 5, (s * 3) / 5, s / 3}, 4, color);
            break;
        case IconId::Star:
            gfx.fillCircle(x + s / 2, y + s / 2, std::max<i32>(3, s / 3), color);
            break;
        case IconId::Clock:
            gfx.drawRoundedOutline(Rect{x + 2, y + 2, s - 4, s - 4}, s / 2, t, color);
            gfx.fillRect(Rect{x + s / 2 - 1, y + s / 4, t, s / 4}, color);
            gfx.fillRect(Rect{x + s / 2, y + s / 2 - 1, s / 4, t}, color);
            break;
        case IconId::Shield:
            gfx.drawRoundedOutline(Rect{x + 3, y + 2, s - 6, s - 4}, 4, t, color);
            gfx.fillRect(Rect{x + s / 2 - 1, y + 5, t, s - 10}, color);
            break;
        case IconId::Gamepad:
        default:
            gfx.drawRoundedOutline(Rect{x + 1, y + s / 4, s - 2, s / 2}, 4, t, color);
            gfx.fillRect(Rect{x + s / 4, y + s / 2 - 1, 4, 2}, color);
            gfx.fillCircle(x + (s * 3) / 4, y + s / 2, 2, color);
            break;
    }
}

void UiRenderer::drawBadge(GraphicsEngine& gfx, FontEngine& font, Rect bounds,
                           const std::string& labelUtf8, Color bg, Color border, Color textCol,
                           bool rtl) const noexcept {
    gfx.drawRoundedPanel(bounds, 6, bg, border, false);
    font.drawString(gfx, Rect{bounds.x + 8, bounds.y, std::max<i32>(0, bounds.w - 16), bounds.h},
                    FontSize::Small, textCol, labelUtf8, rtl, TextAlign::Center);
}

void UiRenderer::drawProgressBar(GraphicsEngine& gfx, Rect bounds, u8 percent,
                                 Color fill, Color track, Color border) const noexcept {
    const u8 pct = (percent > 100) ? 100 : percent;
    gfx.fillRoundedRect(bounds, 4, track);
    gfx.drawRoundedOutline(bounds, 4, 1, border);
    const i32 fillW = ((bounds.w - 4) * pct) / 100;
    if (fillW > 0 && bounds.h > 4) {
        gfx.fillRoundedRect(Rect{bounds.x + 2, bounds.y + 2, fillW, bounds.h - 4}, 3, fill);
    }
}

void UiRenderer::drawButtonHint(GraphicsEngine& gfx, FontEngine& font, i32 x, i32 y,
                                const char* btnGlyph, const std::string& labelUtf8,
                                Color btnColor, Color textColor, bool rtl) const noexcept {
    const bool hd1080 = gfx.display().is1080p;
    const i32 badgeW = hd1080 ? 52 : 38;
    const i32 h = hd1080 ? 28 : 22;
    const i32 labelW = 160;
    const i32 badgeX = rtl ? (x + labelW + 8) : x;
    const i32 labelX = rtl ? x : (x + badgeW + 8);
    gfx.drawRoundedPanel(Rect{badgeX, y, badgeW, h}, 5, Color{18, 28, 52, 225}, btnColor, false);
    font.drawString(gfx, Rect{badgeX, y, badgeW, h}, FontSize::Small, btnColor,
                    btnGlyph, false, TextAlign::Center);
    font.drawString(gfx, Rect{labelX, y, labelW, h}, FontSize::Small, textColor,
                    labelUtf8, rtl, rtl ? TextAlign::Right : TextAlign::Left);
}

} // namespace nexus
