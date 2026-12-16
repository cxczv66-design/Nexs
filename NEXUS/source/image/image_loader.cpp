#include "image_loader.hpp"
#include "../compatibility/compat_layer.hpp"
#include "../core/nexus_error.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#if defined(NEXUS_HAS_LIBPNG)
#include <png.h>
#endif

namespace nexus {

namespace {

constexpr u8 kPngSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};

bool hasPngSignature(const u8* bytes, std::size_t len) noexcept {
    if (!bytes || len < 8) return false;
    return std::memcmp(bytes, kPngSignature, 8) == 0;
}

#if defined(NEXUS_HAS_LIBPNG)
struct PngMemCursor {
    const u8* data;
    std::size_t size;
    std::size_t offset;
};

void pngReadFromMem(png_structp pngPtr, png_bytep outBytes, png_size_t byteCount) {
    auto* cur = static_cast<PngMemCursor*>(png_get_io_ptr(pngPtr));
    if (!cur || cur->offset + byteCount > cur->size) {
        png_error(pngPtr, "Unexpected EOF in PNG memory buffer");
        return;
    }
    std::memcpy(outBytes, cur->data + cur->offset, byteCount);
    cur->offset += byteCount;
}
#endif

u32 hashString32(const char* s) noexcept {
    u32 h = 2166136261u;
    if (!s) return h;
    while (*s != '\0') {
        h ^= static_cast<u8>(*s++);
        h *= 16777619u;
    }
    return h;
}

} // namespace

Result ImageLoader::inspectPngDimensions(const u8* bytes, std::size_t len,
                                         u32& outWidth, u32& outHeight) noexcept {
    outWidth = 0;
    outHeight = 0;
    if (!hasPngSignature(bytes, len)) {
        return Result::fail(ErrorCode::ParseError);
    }
    // PNG header: 8-byte sig + 4-byte length + 4-byte "IHDR" + 4-byte width + 4-byte height
    if (len < 24) {
        return Result::fail(ErrorCode::ParseError);
    }
    const u32 ihdrLen = readBe32(bytes + 8);
    if (ihdrLen != 13u || std::memcmp(bytes + 12, "IHDR", 4) != 0) {
        return Result::fail(ErrorCode::ParseError);
    }
    const u32 w = readBe32(bytes + 16);
    const u32 h = readBe32(bytes + 20);
    if (w == 0 || h == 0 || w > kMaxImageWidth || h > kMaxImageHeight) {
        return Result::fail(ErrorCode::IoTooLarge);
    }
    const u64 pixelCount = static_cast<u64>(w) * static_cast<u64>(h);
    const u64 maxPixels = static_cast<u64>(kMaxImageWidth) * static_cast<u64>(kMaxImageHeight);
    if (pixelCount > maxPixels || pixelCount * 4ull > TextureCache::kMaxTotalBytes) {
        return Result::fail(ErrorCode::IoTooLarge);
    }
    outWidth = w;
    outHeight = h;
    return Result::success();
}

Result ImageLoader::loadPngFromMemory(const u8* bytes, std::size_t len,
                                      ImageData& outImage, ErrorLog* log) {
    outImage = ImageData{};
    if (!bytes || len == 0) {
        return Result::fail(ErrorCode::InvalidArgument);
    }
    if (len > kMaxImageFileBytes) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::IoTooLarge, "image",
                      "PNG buffer exceeds 4 MiB safety limit.");
        }
        return Result::fail(ErrorCode::IoTooLarge);
    }

    u32 w = 0;
    u32 h = 0;
    const Result dimRes = inspectPngDimensions(bytes, len, w, h);
    if (!dimRes.ok()) {
        if (log) {
            log->push(ErrorSeverity::Warning, dimRes.code, "image",
                      "Rejected invalid or oversized PNG header.");
        }
        return dimRes;
    }

#if defined(NEXUS_HAS_LIBPNG)
    png_structp pngPtr = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!pngPtr) {
        return Result::fail(ErrorCode::OutOfMemory);
    }
    png_infop infoPtr = png_create_info_struct(pngPtr);
    if (!infoPtr) {
        png_destroy_read_struct(&pngPtr, nullptr, nullptr);
        return Result::fail(ErrorCode::OutOfMemory);
    }
    if (setjmp(png_jmpbuf(pngPtr))) {
        png_destroy_read_struct(&pngPtr, &infoPtr, nullptr);
        outImage = ImageData{};
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::ParseError, "image",
                      "libpng decode error.");
        }
        return Result::fail(ErrorCode::ParseError);
    }

    PngMemCursor cursor{bytes, len, 0};
    png_set_read_fn(pngPtr, &cursor, pngReadFromMem);
    png_read_info(pngPtr, infoPtr);

    png_uint_32 pw = 0;
    png_uint_32 ph = 0;
    int bitDepth = 0;
    int colorType = 0;
    png_get_IHDR(pngPtr, infoPtr, &pw, &ph, &bitDepth, &colorType, nullptr, nullptr, nullptr);
    if (pw == 0 || ph == 0 || pw > kMaxImageWidth || ph > kMaxImageHeight) {
        png_destroy_read_struct(&pngPtr, &infoPtr, nullptr);
        return Result::fail(ErrorCode::IoTooLarge);
    }

    if (bitDepth == 16) png_set_strip_16(pngPtr);
    if (colorType == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(pngPtr);
    if (colorType == PNG_COLOR_TYPE_GRAY && bitDepth < 8) png_set_expand_gray_1_2_4_to_8(pngPtr);
    if (png_get_valid(pngPtr, infoPtr, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(pngPtr);
    if (colorType == PNG_COLOR_TYPE_RGB || colorType == PNG_COLOR_TYPE_GRAY ||
        colorType == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(pngPtr, 0xFF, PNG_FILLER_AFTER);
    }
    if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(pngPtr);
    }
    png_read_update_info(pngPtr, infoPtr);

    const std::size_t rowBytes = png_get_rowbytes(pngPtr, infoPtr);
    const std::size_t expectedRowBytes = static_cast<std::size_t>(pw) * 4u;
    if (rowBytes != expectedRowBytes || rowBytes > (TextureCache::kMaxTotalBytes / ph)) {
        png_destroy_read_struct(&pngPtr, &infoPtr, nullptr);
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::ParseError, "image",
                      "Unexpected PNG row stride after RGBA transform.");
        }
        return Result::fail(ErrorCode::ParseError);
    }
    std::vector<u8> rgba(rowBytes * ph);
    std::vector<png_bytep> rowPtrs(ph);
    for (png_uint_32 y = 0; y < ph; ++y) {
        rowPtrs[y] = rgba.data() + static_cast<std::size_t>(y) * rowBytes;
    }
    png_read_image(pngPtr, rowPtrs.data());
    png_destroy_read_struct(&pngPtr, &infoPtr, nullptr);

    outImage.width = static_cast<u32>(pw);
    outImage.height = static_cast<u32>(ph);
    outImage.pixels.resize(static_cast<std::size_t>(pw) * ph);
    for (png_uint_32 y = 0; y < ph; ++y) {
        const u8* src = rgba.data() + static_cast<std::size_t>(y) * rowBytes;
        u32* dst = outImage.pixels.data() + static_cast<std::size_t>(y) * pw;
        for (png_uint_32 x = 0; x < pw; ++x) {
            const u8 r = src[x * 4 + 0];
            const u8 g = src[x * 4 + 1];
            const u8 b = src[x * 4 + 2];
            const u8 a = src[x * 4 + 3];
            dst[x] = (static_cast<u32>(a) << 24) |
                     (static_cast<u32>(r) << 16) |
                     (static_cast<u32>(g) << 8) |
                     static_cast<u32>(b);
        }
    }
    outImage.fromDisk = true;
    return Result::success();
#else
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::NotImplemented, "image",
                  "libpng not linked in this build; using fallback cover generator.");
    }
    return Result::fail(ErrorCode::NotImplemented);
#endif
}

Result ImageLoader::loadPngFile(const char* path, ImageData& outImage, ErrorLog* log) {
    outImage = ImageData{};
    if (!CompatibilityLayer::isPathSafeForRead(path)) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::SecurityPathBlocked, "image",
                      "Blocked unsafe image read path.");
        }
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }

    std::FILE* fp = std::fopen(path, "rb");
    if (!fp) {
        return Result::fail(ErrorCode::IoOpenFailed);
    }

    if (std::fseek(fp, 0, SEEK_END) != 0) {
        std::fclose(fp);
        return Result::fail(ErrorCode::IoReadFailed);
    }
    const long fileLen = std::ftell(fp);
    if (fileLen <= 0 || static_cast<std::size_t>(fileLen) > kMaxImageFileBytes) {
        std::fclose(fp);
        return Result::fail(fileLen <= 0 ? ErrorCode::IoReadFailed : ErrorCode::IoTooLarge);
    }
    std::rewind(fp);

    std::vector<u8> buf(static_cast<std::size_t>(fileLen));
    const std::size_t got = std::fread(buf.data(), 1, buf.size(), fp);
    std::fclose(fp);
    if (got != buf.size()) {
        return Result::fail(ErrorCode::IoReadFailed);
    }
    return loadPngFromMemory(buf.data(), buf.size(), outImage, log);
}

ImageData ImageLoader::generateFallbackCover(const char* titleId, Color primary, Color secondary,
                                           u32 width, u32 height) {
    ImageData img;
    img.width = std::max<u32>(16u, std::min<u32>(width, 320u));
    img.height = std::max<u32>(16u, std::min<u32>(height, 320u));
    img.fromDisk = false;
    img.pixels.resize(static_cast<std::size_t>(img.width) * img.height);

    const u32 h = hashString32(titleId);
    const u32 shiftR = (h & 0x1Fu);
    const u32 shiftG = ((h >> 5) & 0x0Fu);
    const u32 shiftB = ((h >> 9) & 0x1Fu);
    const i32 cx = static_cast<i32>(img.width / 2u);
    const i32 cy = static_cast<i32>((img.height * 46u) / 100u);
    const i32 rad = static_cast<i32>(std::min(img.width, img.height) / 3u);
    const i32 radSq = std::max<i32>(1, rad * rad);
    const i32 innerRadSq = std::max<i32>(1, (rad * 55) / 100 * ((rad * 55) / 100));

    for (u32 y = 0; y < img.height; ++y) {
        const u32 ty = (y * 255u) / (img.height > 1 ? img.height - 1 : 1);
        const i32 dy = static_cast<i32>(y) - cy;
        const bool topRibbon = (y >= 4 && y <= 6);
        const bool botFooter = (y + 18 >= img.height && y + 2 < img.height);
        for (u32 x = 0; x < img.width; ++x) {
            const u32 tx = (x * 255u) / (img.width > 1 ? img.width - 1 : 1);
            const i32 dx = static_cast<i32>(x) - cx;

            // Deep obsidian radial base + dual neon diagonal wash
            const u32 blend = (tx + ty) >> 1;
            u32 r = 8 + (primary.r * (255u - blend) + secondary.r * blend) / 420u + (shiftR >> 1);
            u32 g = 11 + (primary.g * (255u - tx) + secondary.g * tx) / 460u + (shiftG >> 1);
            u32 b = 22 + (primary.b * (255u - ty) + secondary.b * ty) / 320u + (shiftB >> 1);

            // Central neon spotlight aura
            const i32 d2 = dx * dx + dy * dy;
            if (d2 < radSq * 2) {
                const u32 aura = static_cast<u32>(((radSq * 2 - d2) * 140) / (radSq * 2));
                r += (primary.r * aura) / 360u;
                g += (primary.g * aura) / 360u;
                b += (primary.b * aura) / 360u;
            }

            // Geometric diamond/hex emblem in cover center
            const i32 manhattan = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
            const bool diamondRing = (manhattan >= rad - 4 && manhattan <= rad - 1);
            const bool coreOrb = (d2 <= innerRadSq && d2 >= innerRadSq - 220);
            const bool diagStripe = (((x + y + (h % 28u)) % 28u) < 2u);
            const bool border = (x < 2 || y < 2 || x + 2 >= img.width || y + 2 >= img.height);

            if (border) {
                r = (y < img.height / 2) ? primary.r : secondary.r;
                g = (y < img.height / 2) ? primary.g : secondary.g;
                b = (y < img.height / 2) ? primary.b : secondary.b;
            } else if (topRibbon && x > 6 && x + 6 < img.width) {
                r = primary.r;
                g = primary.g;
                b = primary.b;
            } else if (diamondRing || coreOrb) {
                r = std::min<u32>(255u, (r + primary.r + 140u) / 2u);
                g = std::min<u32>(255u, (g + primary.g + 150u) / 2u);
                b = std::min<u32>(255u, (b + primary.b + 165u) / 2u);
            } else if (botFooter) {
                r = (r * 3u) / 5u;
                g = (g * 3u) / 5u;
                b = (b * 3u) / 5u + 8u;
            } else if (diagStripe) {
                r = std::min<u32>(255u, r + 14u);
                g = std::min<u32>(255u, g + 18u);
                b = std::min<u32>(255u, b + 26u);
            }

            r = std::min<u32>(255u, r);
            g = std::min<u32>(255u, g);
            b = std::min<u32>(255u, b);
            img.pixels[static_cast<std::size_t>(y) * img.width + x] =
                (0xFFu << 24) | (r << 16) | (g << 8) | b;
        }
    }
    return img;
}

void TextureCache::clear() noexcept {
    m_entries.clear();
    m_totalBytes = 0;
    m_tick = 0;
}

void TextureCache::recomputeTotalBytes() noexcept {
    std::size_t total = 0;
    for (const auto& entry : m_entries) {
        total += entry.image.byteSize();
    }
    m_totalBytes = total;
}

void TextureCache::evictIfNeeded(std::size_t incomingBytes) noexcept {
    while (!m_entries.empty() &&
           (m_entries.size() >= kMaxEntries || m_totalBytes + incomingBytes > kMaxTotalBytes)) {
        auto oldest = std::min_element(m_entries.begin(), m_entries.end(),
                                       [](const CachedTexture& a, const CachedTexture& b) {
                                           return a.lastUsedTick < b.lastUsedTick;
                                       });
        if (oldest == m_entries.end()) break;
        m_entries.erase(oldest);
        recomputeTotalBytes();
    }
}

const ImageData& TextureCache::getOrQueueCover(const std::string& key,
                                               const std::string& filePath,
                                               const char* titleId,
                                               Color primary,
                                               Color secondary) {
    ++m_tick;
    for (auto& entry : m_entries) {
        if (entry.key == key) {
            entry.lastUsedTick = m_tick;
            return entry.image;
        }
    }

    ImageData fallback = ImageLoader::generateFallbackCover(titleId, primary, secondary, 128, 128);
    evictIfNeeded(fallback.byteSize());

    CachedTexture tex;
    tex.key = key;
    tex.sourcePath = filePath;
    tex.image = std::move(fallback);
    tex.fallbackPrimary = primary;
    tex.fallbackSecondary = secondary;
    tex.lastUsedTick = m_tick;
    tex.loadPending = !filePath.empty();
    tex.loadAttempted = filePath.empty();
    m_entries.push_back(std::move(tex));
    recomputeTotalBytes();
    return m_entries.back().image;
}

std::size_t TextureCache::stepLazyLoads(std::size_t maxPerFrame, ErrorLog* log) {
    std::size_t processed = 0;
    for (auto& entry : m_entries) {
        if (processed >= maxPerFrame) break;
        if (!entry.loadPending || entry.loadAttempted) continue;

        entry.loadPending = false;
        entry.loadAttempted = true;
        ++processed;

        ImageData loaded;
        if (ImageLoader::loadPngFile(entry.sourcePath.c_str(), loaded, log).ok() && loaded.valid()) {
            const std::size_t oldBytes = entry.image.byteSize();
            const std::size_t newBytes = loaded.byteSize();
            if (newBytes <= kMaxTotalBytes) {
                if (m_totalBytes >= oldBytes) {
                    m_totalBytes -= oldBytes;
                }
                entry.image = ImageData{};
                evictIfNeeded(newBytes);
                entry.image = std::move(loaded);
                recomputeTotalBytes();
            }
        }
    }
    return processed;
}

std::size_t TextureCache::pendingCount() const noexcept {
    std::size_t c = 0;
    for (const auto& e : m_entries) {
        if (e.loadPending && !e.loadAttempted) ++c;
    }
    return c;
}

} // namespace nexus
