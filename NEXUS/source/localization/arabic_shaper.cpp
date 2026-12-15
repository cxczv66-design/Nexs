#include "arabic_shaper.hpp"
#include <algorithm>

namespace nexus {

namespace {

struct ArabicForm {
    u32 cp;
    u32 isolated;
    u32 finalForm;
    u32 initialForm; // 0 if non-joining on left
    u32 medialForm;  // 0 if non-joining on left
};

// Standard Arabic letters U+0621..U+064A mapped to Presentation Forms-B
constexpr ArabicForm kArabicTable[] = {
    {0x0621, 0xFE80, 0x0000, 0x0000, 0x0000}, // Hamza
    {0x0622, 0xFE81, 0xFE82, 0x0000, 0x0000}, // Alef Madda
    {0x0623, 0xFE83, 0xFE84, 0x0000, 0x0000}, // Alef Hamza Above
    {0x0624, 0xFE85, 0xFE86, 0x0000, 0x0000}, // Waw Hamza
    {0x0625, 0xFE87, 0xFE88, 0x0000, 0x0000}, // Alef Hamza Below
    {0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C}, // Yeh Hamza
    {0x0627, 0xFE8D, 0xFE8E, 0x0000, 0x0000}, // Alef
    {0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92}, // Beh
    {0x0629, 0xFE93, 0xFE94, 0x0000, 0x0000}, // Teh Marbuta
    {0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98}, // Teh
    {0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C}, // Theh
    {0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0}, // Jeem
    {0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4}, // Hah
    {0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8}, // Khah
    {0x062F, 0xFEA9, 0xFEAA, 0x0000, 0x0000}, // Dal
    {0x0630, 0xFEAB, 0xFEAC, 0x0000, 0x0000}, // Thal
    {0x0631, 0xFEAD, 0xFEAE, 0x0000, 0x0000}, // Reh
    {0x0632, 0xFEAF, 0xFEB0, 0x0000, 0x0000}, // Zain
    {0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4}, // Seen
    {0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8}, // Sheen
    {0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC}, // Sad
    {0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0}, // Dad
    {0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4}, // Tah
    {0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8}, // Zah
    {0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC}, // Ain
    {0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0}, // Ghain
    {0x0640, 0x0640, 0x0640, 0x0640, 0x0640}, // Tatweel
    {0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4}, // Feh
    {0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8}, // Qaf
    {0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC}, // Kaf
    {0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0}, // Lam
    {0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4}, // Meem
    {0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8}, // Noon
    {0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC}, // Heh
    {0x0648, 0xFEED, 0xFEEE, 0x0000, 0x0000}, // Waw
    {0x0649, 0xFEEF, 0xFEF0, 0x0000, 0x0000}, // Alef Maksura
    {0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4}  // Yeh
};

const ArabicForm* findArabicForm(u32 cp) noexcept {
    for (const auto& entry : kArabicTable) {
        if (entry.cp == cp) {
            return &entry;
        }
    }
    return nullptr;
}

bool isTransparentMark(u32 cp) noexcept {
    return (cp >= 0x064Bu && cp <= 0x065Fu) || cp == 0x0670u;
}

bool isLtrTokenChar(u32 cp) noexcept {
    return (cp >= '0' && cp <= '9') ||
           (cp >= 'A' && cp <= 'Z') ||
           (cp >= 'a' && cp <= 'z') ||
           cp == '_' || cp == '.' || cp == '-' || cp == '/';
}

u32 mirrorRtlChar(u32 cp) noexcept {
    switch (cp) {
        case '(': return ')';
        case ')': return '(';
        case '[': return ']';
        case ']': return '[';
        case '{': return '}';
        case '}': return '{';
        case '<': return '>';
        case '>': return '<';
        default:  return cp;
    }
}

bool canConnectAfter(u32 cp) noexcept {
    const ArabicForm* f = findArabicForm(cp);
    return f != nullptr && f->initialForm != 0;
}

bool canConnectBefore(u32 cp) noexcept {
    const ArabicForm* f = findArabicForm(cp);
    return f != nullptr && f->finalForm != 0;
}

u32 lamAlefLigature(u32 alefCp, bool joinPrev) noexcept {
    switch (alefCp) {
        case 0x0622: return joinPrev ? 0xFEF6u : 0xFEF5u; // Lam + Alef Madda
        case 0x0623: return joinPrev ? 0xFEF8u : 0xFEF7u; // Lam + Alef Hamza Above
        case 0x0625: return joinPrev ? 0xFEFAu : 0xFEF9u; // Lam + Alef Hamza Below
        case 0x0627: return joinPrev ? 0xFEFCu : 0xFEFBu; // Lam + Alef
        default: return 0;
    }
}

} // namespace

std::vector<u32> ArabicShaper::decodeUtf8(const std::string& utf8) {
    std::vector<u32> out;
    std::size_t i = 0;
    const std::size_t n = utf8.size();

    while (i < n) {
        const u8 b0 = static_cast<u8>(utf8[i]);
        if (b0 < 0x80u) {
            out.push_back(b0);
            ++i;
        } else if ((b0 & 0xE0u) == 0xC0u && i + 1 < n) {
            const u8 b1 = static_cast<u8>(utf8[i + 1]);
            if ((b1 & 0xC0u) == 0x80u) {
                out.push_back(((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu));
                i += 2;
            } else {
                out.push_back('?');
                ++i;
            }
        } else if ((b0 & 0xF0u) == 0xE0u && i + 2 < n) {
            const u8 b1 = static_cast<u8>(utf8[i + 1]);
            const u8 b2 = static_cast<u8>(utf8[i + 2]);
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
                out.push_back(((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu));
                i += 3;
            } else {
                out.push_back('?');
                ++i;
            }
        } else if ((b0 & 0xF8u) == 0xF0u && i + 3 < n) {
            const u8 b1 = static_cast<u8>(utf8[i + 1]);
            const u8 b2 = static_cast<u8>(utf8[i + 2]);
            const u8 b3 = static_cast<u8>(utf8[i + 3]);
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
                out.push_back(((b0 & 0x07u) << 18) | ((b1 & 0x3Fu) << 12) |
                              ((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu));
                i += 4;
            } else {
                out.push_back('?');
                ++i;
            }
        } else {
            out.push_back('?');
            ++i;
        }
    }
    return out;
}

std::string ArabicShaper::encodeUtf8(const std::vector<u32>& codepoints) {
    std::string out;
    for (u32 cp : codepoints) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xF0u | ((cp >> 18) & 0x07u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }
    return out;
}

bool ArabicShaper::isArabicCodepoint(u32 cp) noexcept {
    return (cp >= 0x0600u && cp <= 0x06FFu) ||
           (cp >= 0xFE70u && cp <= 0xFEFFu);
}

std::vector<u32> ArabicShaper::shapeArabic(const std::vector<u32>& logicalCodepoints) {
    std::vector<u32> shaped;
    shaped.reserve(logicalCodepoints.size());

    const std::size_t n = logicalCodepoints.size();
    for (std::size_t i = 0; i < n; ++i) {
        const u32 cur = logicalCodepoints[i];
        if (isTransparentMark(cur)) {
            continue;
        }

        const ArabicForm* form = findArabicForm(cur);
        if (!form) {
            shaped.push_back(cur);
            continue;
        }

        // Find previous non-transparent character
        bool joinPrev = false;
        for (std::size_t p = i; p > 0; --p) {
            const u32 prevCp = logicalCodepoints[p - 1];
            if (isTransparentMark(prevCp)) continue;
            joinPrev = canConnectAfter(prevCp) && canConnectBefore(cur);
            break;
        }

        // Check Lam-Alef ligature
        if (cur == 0x0644u) {
            std::size_t nextIdx = i + 1;
            while (nextIdx < n && isTransparentMark(logicalCodepoints[nextIdx])) {
                ++nextIdx;
            }
            if (nextIdx < n) {
                const u32 lig = lamAlefLigature(logicalCodepoints[nextIdx], joinPrev);
                if (lig != 0) {
                    shaped.push_back(lig);
                    i = nextIdx;
                    continue;
                }
            }
        }

        // Find next non-transparent character
        bool joinNext = false;
        for (std::size_t q = i + 1; q < n; ++q) {
            const u32 nextCp = logicalCodepoints[q];
            if (isTransparentMark(nextCp)) continue;
            joinNext = (form->initialForm != 0) && canConnectBefore(nextCp);
            break;
        }

        u32 glyph = form->isolated;
        if (joinPrev && joinNext && form->medialForm != 0) {
            glyph = form->medialForm;
        } else if (joinPrev && form->finalForm != 0) {
            glyph = form->finalForm;
        } else if (joinNext && form->initialForm != 0) {
            glyph = form->initialForm;
        }
        shaped.push_back(glyph);
    }

    return shaped;
}

std::vector<u32> ArabicShaper::toVisualOrder(const std::string& utf8, bool baseRtl) {
    const std::vector<u32> decoded = decodeUtf8(utf8);
    const std::vector<u32> shaped = shapeArabic(decoded);

    if (!baseRtl) {
        return shaped;
    }

    // Reverse entire line for RTL visual L->R drawing, mirror brackets, then restore
    // embedded LTR spans (Latin words / numbers such as "NEXUS", "PKG", "1080p", "01").
    std::vector<u32> visual(shaped.rbegin(), shaped.rend());
    for (u32& cp : visual) {
        cp = mirrorRtlChar(cp);
    }
    std::size_t i = 0;
    while (i < visual.size()) {
        if (isLtrTokenChar(visual[i])) {
            std::size_t j = i;
            while (j < visual.size() &&
                   (isLtrTokenChar(visual[j]) ||
                    (visual[j] == ' ' && j + 1 < visual.size() && isLtrTokenChar(visual[j + 1])))) {
                ++j;
            }
            std::reverse(visual.begin() + static_cast<std::ptrdiff_t>(i),
                         visual.begin() + static_cast<std::ptrdiff_t>(j));
            i = j;
        } else {
            ++i;
        }
    }
    return visual;
}

} // namespace nexus
