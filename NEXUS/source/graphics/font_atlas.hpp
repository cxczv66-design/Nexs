#pragma once

#include "../core/nexus_types.hpp"

namespace nexus {

// Compact 8x12 bitmap glyph atlas for Milestone 01 zero-dependency RSX rendering.
// Supports printable ASCII (0x20..0x7E) and Arabic Presentation Forms-B (0xFE80..0xFEFC).
// Milestone 02 replaces/augments this with FreeType2 anti-aliased TTF rendering.
struct GlyphBitmap {
    u8 rows[12];
};

GlyphBitmap lookupGlyph(u32 codepoint) noexcept;

} // namespace nexus
