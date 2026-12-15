#include "font_engine.hpp"
#include "../core/nexus_error.hpp"
#include "../graphics/font_atlas.hpp"
#include "../localization/arabic_shaper.hpp"
#include "../storage/storage_engine.hpp"

#include <algorithm>

#if defined(NEXUS_HAS_FREETYPE)
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

namespace nexus {

FontEngine::~FontEngine() noexcept {
    shutdown();
}

Result FontEngine::init(const StorageEngine& storage,
                        const char* latinTtfPath,
                        const char* arabicTtfPath,
                        ErrorLog* log) noexcept {
    shutdown();
    m_initialized = true;
    m_freeTypeActive = false;

#if defined(NEXUS_HAS_FREETYPE)
    FT_Library lib = nullptr;
    if (FT_Init_FreeType(&lib) == 0 && lib != nullptr) {
        m_ftLibrary = lib;
        FT_Face latin = nullptr;
        FT_Face arabic = nullptr;
        if (latinTtfPath && storage.fileExists(latinTtfPath)) {
            if (FT_New_Face(lib, latinTtfPath, 0, &latin) == 0) {
                m_ftLatinFace = latin;
            }
        }
        if (arabicTtfPath && storage.fileExists(arabicTtfPath)) {
            if (FT_New_Face(lib, arabicTtfPath, 0, &arabic) == 0) {
                m_ftArabicFace = arabic;
            }
        }
        if (m_ftLatinFace != nullptr || m_ftArabicFace != nullptr) {
            m_freeTypeActive = true;
            if (log) {
                log->push(ErrorSeverity::Info, ErrorCode::Ok, "font",
                          "FreeType2 TTF font renderer initialized.");
            }
            return Result::success();
        }
        // Neither TTF loaded: release FT_Library immediately and fall back cleanly
        FT_Done_FreeType(lib);
        m_ftLibrary = nullptr;
    }
    if (log) {
        log->push(ErrorSeverity::Warning, ErrorCode::IoOpenFailed, "font",
                  "TTF font files not found; using built-in 8x12 bitmap fallback.");
    }
#else
    (void)storage;
    (void)latinTtfPath;
    (void)arabicTtfPath;
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "font",
                  "FontEngine initialized with built-in bilingual bitmap atlas.");
    }
#endif
    return Result::success();
}

void FontEngine::shutdown() noexcept {
#if defined(NEXUS_HAS_FREETYPE)
    if (m_ftLatinFace) {
        FT_Done_Face(static_cast<FT_Face>(m_ftLatinFace));
        m_ftLatinFace = nullptr;
    }
    if (m_ftArabicFace) {
        FT_Done_Face(static_cast<FT_Face>(m_ftArabicFace));
        m_ftArabicFace = nullptr;
    }
    if (m_ftLibrary) {
        FT_Done_FreeType(static_cast<FT_Library>(m_ftLibrary));
        m_ftLibrary = nullptr;
    }
#endif
    m_cache.clear();
    m_freeTypeActive = false;
    m_initialized = false;
    m_useCounter = 0;
}

i32 FontEngine::bitmapScaleFor(FontSize size, bool is1080p) noexcept {
    switch (size) {
        case FontSize::Small:   return is1080p ? 2 : 1;
        case FontSize::Body:    return is1080p ? 2 : 1;
        case FontSize::Heading: return is1080p ? 3 : 2;
        case FontSize::Display: return is1080p ? 4 : 3;
        default:                return 1;
    }
}

i32 FontEngine::pixelHeight(FontSize size, bool is1080p) const noexcept {
    if (m_freeTypeActive) {
        switch (size) {
            case FontSize::Small:   return is1080p ? 18 : 13;
            case FontSize::Body:    return is1080p ? 22 : 16;
            case FontSize::Heading: return is1080p ? 30 : 22;
            case FontSize::Display: return is1080p ? 40 : 28;
            default:                return 18;
        }
    }
    return 12 * bitmapScaleFor(size, is1080p);
}

i32 FontEngine::lineHeight(FontSize size, bool is1080p) const noexcept {
    return pixelHeight(size, is1080p) + (is1080p ? 6 : 4);
}

void FontEngine::evictOldestIfFull() noexcept {
    if (m_cache.size() < kMaxCachedGlyphs) return;
    auto oldest = std::min_element(m_cache.begin(), m_cache.end(),
                                   [](const CachedGlyph& a, const CachedGlyph& b) {
                                       return a.lastUsedStamp < b.lastUsedStamp;
                                   });
    if (oldest != m_cache.end()) {
        m_cache.erase(oldest);
    }
}

const CachedGlyph* FontEngine::getOrRasterizeFtGlyph(u32 codepoint, u16 pxSize) noexcept {
#if defined(NEXUS_HAS_FREETYPE)
    if (!m_freeTypeActive || pxSize == 0) return nullptr;
    const u16 safePx = std::min<u16>(pxSize, 128u);
    for (auto& g : m_cache) {
        if (g.valid && g.codepoint == codepoint && g.pxSize == safePx) {
            g.lastUsedStamp = ++m_useCounter;
            return &g;
        }
    }

    FT_Face primary = ArabicShaper::isArabicCodepoint(codepoint) && m_ftArabicFace
                          ? static_cast<FT_Face>(m_ftArabicFace)
                          : static_cast<FT_Face>(m_ftLatinFace ? m_ftLatinFace : m_ftArabicFace);
    if (!primary) return nullptr;

    FT_UInt glyphIndex = FT_Get_Char_Index(primary, codepoint);
    if (glyphIndex == 0 && m_ftLatinFace && primary != static_cast<FT_Face>(m_ftLatinFace)) {
        primary = static_cast<FT_Face>(m_ftLatinFace);
        glyphIndex = FT_Get_Char_Index(primary, codepoint);
    }
    if (glyphIndex == 0) return nullptr;

    if (FT_Set_Pixel_Sizes(primary, 0, safePx) != 0) {
        return nullptr;
    }
    if (FT_Load_Glyph(primary, glyphIndex, FT_LOAD_RENDER) != 0) {
        return nullptr;
    }

    const FT_GlyphSlot slot = primary->glyph;
    if (static_cast<u64>(slot->bitmap.width) > 256ull ||
        static_cast<u64>(slot->bitmap.rows) > 256ull) {
        return nullptr;
    }

    evictOldestIfFull();
    CachedGlyph item{};
    item.codepoint = codepoint;
    item.pxSize = safePx;
    item.width = static_cast<u16>(slot->bitmap.width);
    item.height = static_cast<u16>(slot->bitmap.rows);
    item.bearingX = static_cast<i16>(slot->bitmap_left);
    item.bearingY = static_cast<i16>(slot->bitmap_top);
    item.advanceX = static_cast<i16>(slot->advance.x >> 6);
    item.valid = true;
    item.lastUsedStamp = ++m_useCounter;
    const std::size_t bytes = static_cast<std::size_t>(item.width) * item.height;
    if (bytes > 0 && slot->bitmap.buffer) {
        item.alpha.resize(bytes, 0);
        const i32 srcPitch = slot->bitmap.pitch;
        const std::size_t absPitch = static_cast<std::size_t>(srcPitch < 0 ? -srcPitch : srcPitch);
        if (absPitch >= item.width) {
            for (u16 r = 0; r < item.height; ++r) {
                const std::size_t srcRowIdx = (srcPitch < 0) ? (item.height - 1u - r) : r;
                const u8* srcRow = slot->bitmap.buffer + srcRowIdx * absPitch;
                u8* dstRow = item.alpha.data() + static_cast<std::size_t>(r) * item.width;
                std::copy(srcRow, srcRow + item.width, dstRow);
            }
        }
    }
    m_cache.push_back(std::move(item));
    return &m_cache.back();
#else
    (void)codepoint;
    (void)pxSize;
    return nullptr;
#endif
}

i32 FontEngine::measureWidth(const std::vector<u32>& visualCodepoints, FontSize size, bool is1080p) noexcept {
    if (visualCodepoints.empty()) return 0;
    if (!m_freeTypeActive) {
        return GraphicsEngine::measureTextWidth(visualCodepoints, bitmapScaleFor(size, is1080p));
    }
    const u16 pxSize = static_cast<u16>(pixelHeight(size, is1080p));
    i32 total = 0;
    for (u32 cp : visualCodepoints) {
        const CachedGlyph* g = getOrRasterizeFtGlyph(cp, pxSize);
        total += g ? static_cast<i32>(g->advanceX) : (8 * bitmapScaleFor(size, is1080p));
    }
    return total;
}

void FontEngine::drawText(GraphicsEngine& gfx, i32 x, i32 y, FontSize size, Color color,
                          const std::vector<u32>& visualCodepoints) noexcept {
    const bool is1080p = gfx.display().is1080p;
    if (!m_freeTypeActive) {
        gfx.drawVisualText(x, y, bitmapScaleFor(size, is1080p), color, visualCodepoints);
        return;
    }

    const u16 pxSize = static_cast<u16>(pixelHeight(size, is1080p));
    const i32 baselineY = y + (pxSize * 4) / 5;
    i32 penX = x;

    for (u32 cp : visualCodepoints) {
        const CachedGlyph* g = getOrRasterizeFtGlyph(cp, pxSize);
        if (!g) {
            const std::vector<u32> single{cp};
            gfx.drawVisualText(penX, y, bitmapScaleFor(size, is1080p), color, single);
            penX += 8 * bitmapScaleFor(size, is1080p);
            continue;
        }
        const i32 gx0 = penX + g->bearingX;
        const i32 gy0 = baselineY - g->bearingY;
        for (u16 row = 0; row < g->height; ++row) {
            for (u16 col = 0; col < g->width; ++col) {
                const u8 cov = g->alpha[static_cast<std::size_t>(row) * g->width + col];
                if (cov > 0) {
                    gfx.drawAlphaPixel(gx0 + col, gy0 + row, color, cov);
                }
            }
        }
        penX += g->advanceX;
    }
}

void FontEngine::drawAlignedText(GraphicsEngine& gfx, Rect bounds, FontSize size, Color color,
                                 const std::vector<u32>& visualCodepoints,
                                 bool rightToLeft, TextAlign align) noexcept {
    const bool is1080p = gfx.display().is1080p;
    const i32 textW = measureWidth(visualCodepoints, size, is1080p);
    const i32 textH = pixelHeight(size, is1080p);
    const i32 drawY = bounds.y + std::max<i32>(0, (bounds.h - textH) / 2);

    TextAlign resolved = align;
    if (resolved == TextAlign::Auto) {
        resolved = rightToLeft ? TextAlign::Right : TextAlign::Left;
    }

    i32 drawX = bounds.x;
    if (resolved == TextAlign::Right) {
        drawX = bounds.x + bounds.w - textW;
    } else if (resolved == TextAlign::Center) {
        drawX = bounds.x + (bounds.w - textW) / 2;
    }

    drawText(gfx, drawX, drawY, size, color, visualCodepoints);
}

void FontEngine::drawString(GraphicsEngine& gfx, Rect bounds, FontSize size, Color color,
                            const std::string& utf8Text, bool rightToLeft,
                            TextAlign align) noexcept {
    const std::vector<u32> visual = ArabicShaper::toVisualOrder(utf8Text, rightToLeft);
    drawAlignedText(gfx, bounds, size, color, visual, rightToLeft, align);
}

} // namespace nexus
