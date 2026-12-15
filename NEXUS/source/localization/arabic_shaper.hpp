#pragma once

#include "../core/nexus_types.hpp"
#include <string>
#include <vector>

namespace nexus {

class ArabicShaper {
public:
    // Decodes UTF-8 string into Unicode codepoints (replaces invalid sequences with '?').
    static std::vector<u32> decodeUtf8(const std::string& utf8);

    // Encodes Unicode codepoints back to UTF-8.
    static std::string encodeUtf8(const std::vector<u32>& codepoints);

    // Returns true if the codepoint is in Arabic base or presentation form blocks.
    static bool isArabicCodepoint(u32 cp) noexcept;

    // Shapes Arabic letters into Presentation Forms-B (Isolated/Initial/Medial/Final)
    // and collapses Lam-Alef ligatures (U+FEF5..U+FEFC).
    static std::vector<u32> shapeArabic(const std::vector<u32>& logicalCodepoints);

    // Converts a shaped logical line into visual left-to-right glyph order.
    // When baseRtl is true, Arabic runs are reversed for L->R framebuffer drawing while
    // embedded LTR tokens (e.g., "NEXUS", "1080p", "PS3") preserve left-to-right order.
    static std::vector<u32> toVisualOrder(const std::string& utf8, bool baseRtl);
};

} // namespace nexus
