#pragma once

#include "../core/nexus_config.hpp"
#include "../core/nexus_types.hpp"
#include <vector>

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <rsx/gcm_sys.h>
#include <rsx/rsx.h>
#endif

namespace nexus {

class ErrorLog;

struct DisplayInfo {
    u32 width{1280};
    u32 height{720};
    u32 pitch{1280 * 4};
    bool is1080p{false};
};

class GraphicsEngine {
public:
    GraphicsEngine() noexcept = default;
    ~GraphicsEngine() noexcept;

    GraphicsEngine(const GraphicsEngine&) = delete;
    GraphicsEngine& operator=(const GraphicsEngine&) = delete;

    Result init(PreferredVideoMode mode, ErrorLog* log = nullptr) noexcept;
    void shutdown() noexcept;

    void beginFrame() noexcept;
    void endFrameAndFlip() noexcept;

    const DisplayInfo& display() const noexcept { return m_display; }
    Rect safeAreaRect(u8 overscanPercent) const noexcept;

    // Scissor clipping (intersected with active framebuffer bounds)
    void setScissor(Rect rect) noexcept;
    void clearScissor() noexcept;
    Rect activeScissor() const noexcept { return m_scissor; }
    bool hasScissor() const noexcept { return m_hasScissor; }

    // 2D Neon/Glass UI Primitives
    void clearBackdrop() noexcept;
    void clearGradientBackdrop(Color top, Color bottom, Color topAccent, Color bottomAccent, bool drawGrid = false) noexcept;
    void clearCinematicBackdrop(Color top, Color bottom, Color topAccent, Color bottomAccent,
                                Color ambientSpotlight, bool drawGrid = false) noexcept;
    void fillRect(Rect rect, Color color) noexcept;
    void fillHorizontalGradientRect(Rect rect, Color left, Color right) noexcept;
    void fillRoundedRect(Rect rect, i32 radius, Color color) noexcept;
    void fillCircle(i32 cx, i32 cy, i32 radius, Color color) noexcept;
    void drawRectOutline(Rect rect, i32 thickness, Color color) noexcept;
    void drawRoundedOutline(Rect rect, i32 radius, i32 thickness, Color color) noexcept;
    void drawGlassPanel(Rect rect, Color fill, Color border, bool focused = false) noexcept;
    void drawRoundedPanel(Rect rect, i32 radius, Color fill, Color border,
                          bool focused = false, Color glowColor = Color{0, 224, 255, 110}) noexcept;
    void drawDropShadow(Rect rect, i32 radius, i32 spread, u8 maxAlpha = 90) noexcept;
    void drawFocusGlow(Rect rect, Color neonColor) noexcept;

    // ARGB8888 Image / Texture Blitting (fixed-point scaled, clipped, alpha-blended)
    void blitArgbImage(Rect dst, const u32* argbPixels, u32 srcW, u32 srcH, u8 globalAlpha = 255) noexcept;
    void blitRoundedArgbImage(Rect dst, i32 radius, const u32* argbPixels, u32 srcW, u32 srcH, u8 globalAlpha = 255) noexcept;

    // Raw pixel / glyph coverage helper (used by FontEngine and UIRenderer)
    void drawAlphaPixel(i32 x, i32 y, Color color, u8 coverage) noexcept;

    // UTF-8 / Shaped-Visual Codepoint Text Rendering (legacy 8x12 path preserved for M1 callers)
    void drawVisualText(i32 x, i32 y, i32 scale, Color color,
                        const std::vector<u32>& visualCodepoints) noexcept;
    void drawAlignedText(Rect bounds, i32 scale, Color color,
                         const std::vector<u32>& visualCodepoints,
                         bool rightToLeft) noexcept;

    static i32 measureTextWidth(const std::vector<u32>& visualCodepoints, i32 scale) noexcept;
    static Color blendXrgb(Color bg, Color fg) noexcept;
    static Color scaleColorBrightness(Color c, u8 brightnessPercent) noexcept;

    // Host test inspection helper
    const u32* activePixels() const noexcept { return m_activeBuffer; }
    bool hasBackdropCache() const noexcept { return m_backdropCacheValid; }

private:
    struct BackdropCacheKey {
        u32 width{0};
        u32 height{0};
        u32 topXrgb{0};
        u32 bottomXrgb{0};
        u32 topAccXrgb{0};
        u32 botAccXrgb{0};
        u32 ambientXrgb{0};
        u8 ambientAlpha{0};
        bool drawGrid{false};

        bool operator==(const BackdropCacheKey& o) const noexcept {
            return width == o.width && height == o.height &&
                   topXrgb == o.topXrgb && bottomXrgb == o.bottomXrgb &&
                   topAccXrgb == o.topAccXrgb && botAccXrgb == o.botAccXrgb &&
                   ambientXrgb == o.ambientXrgb && ambientAlpha == o.ambientAlpha &&
                   drawGrid == o.drawGrid;
        }
    };

    void cleanupResources() noexcept;
    void putPixelBlended(i32 x, i32 y, Color color) noexcept;
    bool clipRectToBounds(Rect rect, i32& x0, i32& y0, i32& x1, i32& y1) const noexcept;

    DisplayInfo m_display{};
    bool m_initialized{false};
    u32 m_currentBuffer{0};
    u32* m_activeBuffer{nullptr};
    bool m_hasScissor{false};
    Rect m_scissor{};

    std::vector<u32> m_shadowBuffer;
    std::vector<u32> m_backdropCache;
    BackdropCacheKey m_backdropKey{};
    bool m_backdropCacheValid{false};

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    gcmContextData* m_context{nullptr};
    void* m_hostAddr{nullptr};
    u32* m_buffers[2]{nullptr, nullptr};
    u32 m_offsets[2]{0, 0};
#else
    std::vector<u32> m_hostBuffers[2];
#endif
};

} // namespace nexus
