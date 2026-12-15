#pragma once

#include "../core/nexus_types.hpp"
#include "../graphics/graphics_engine.hpp"
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;
class StorageEngine;

enum class FontSize : u8 {
    Small = 0,   // Hints, metadata, badges
    Body = 1,    // Standard cards, list rows
    Heading = 2, // Panel titles, section headers
    Display = 3  // Top bar title, featured headline
};

enum class TextAlign : u8 {
    Auto = 0, // Left in LTR, Right in RTL
    Left = 1,
    Center = 2,
    Right = 3
};

struct CachedGlyph {
    u32 codepoint{0};
    u16 pxSize{0};
    u16 width{0};
    u16 height{0};
    i16 bearingX{0};
    i16 bearingY{0};
    i16 advanceX{0};
    bool valid{false};
    u64 lastUsedStamp{0};
    std::vector<u8> alpha;
};

class FontEngine {
public:
    static constexpr std::size_t kMaxCachedGlyphs = 512;

    FontEngine() noexcept = default;
    ~FontEngine() noexcept;

    FontEngine(const FontEngine&) = delete;
    FontEngine& operator=(const FontEngine&) = delete;

    Result init(const StorageEngine& storage,
                const char* latinTtfPath,
                const char* arabicTtfPath,
                ErrorLog* log = nullptr) noexcept;
    void shutdown() noexcept;

    bool isFreeTypeActive() const noexcept { return m_freeTypeActive; }
    std::size_t cachedGlyphCount() const noexcept { return m_cache.size(); }

    i32 pixelHeight(FontSize size, bool is1080p) const noexcept;
    i32 lineHeight(FontSize size, bool is1080p) const noexcept;
    i32 measureWidth(const std::vector<u32>& visualCodepoints, FontSize size, bool is1080p) noexcept;

    void drawText(GraphicsEngine& gfx, i32 x, i32 y, FontSize size, Color color,
                  const std::vector<u32>& visualCodepoints) noexcept;

    void drawAlignedText(GraphicsEngine& gfx, Rect bounds, FontSize size, Color color,
                         const std::vector<u32>& visualCodepoints,
                         bool rightToLeft, TextAlign align = TextAlign::Auto) noexcept;

    // Convenience helper: shapes UTF-8 text via ArabicShaper and draws aligned inside bounds
    void drawString(GraphicsEngine& gfx, Rect bounds, FontSize size, Color color,
                    const std::string& utf8Text, bool rightToLeft,
                    TextAlign align = TextAlign::Auto) noexcept;

private:
    static i32 bitmapScaleFor(FontSize size, bool is1080p) noexcept;
    const CachedGlyph* getOrRasterizeFtGlyph(u32 codepoint, u16 pxSize) noexcept;
    void evictOldestIfFull() noexcept;

    bool m_initialized{false};
    bool m_freeTypeActive{false};
    u64 m_useCounter{0};
    std::vector<CachedGlyph> m_cache;

#if defined(NEXUS_HAS_FREETYPE)
    void* m_ftLibrary{nullptr};
    void* m_ftLatinFace{nullptr};
    void* m_ftArabicFace{nullptr};
#endif
};

} // namespace nexus
