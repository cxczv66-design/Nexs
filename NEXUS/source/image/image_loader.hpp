#pragma once

#include "../core/nexus_types.hpp"
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;

struct ImageData {
    u32 width{0};
    u32 height{0};
    std::vector<u32> pixels; // ARGB8888: 0xAARRGGBB
    bool fromDisk{false};

    bool valid() const noexcept {
        return width > 0 && height > 0 &&
               pixels.size() == static_cast<std::size_t>(width) * height;
    }

    std::size_t byteSize() const noexcept {
        return pixels.size() * sizeof(u32);
    }
};

class ImageLoader {
public:
    static constexpr u32 kMaxImageWidth = 1920u;
    static constexpr u32 kMaxImageHeight = 1080u;
    static constexpr std::size_t kMaxImageFileBytes = 4u * 1024u * 1024u; // 4 MiB cap

    // Reads PNG header dimensions without decoding full pixel payload
    static Result inspectPngDimensions(const u8* bytes, std::size_t len,
                                       u32& outWidth, u32& outHeight) noexcept;

    // Loads PNG from memory buffer (uses libpng+zlib when NEXUS_HAS_LIBPNG is defined)
    static Result loadPngFromMemory(const u8* bytes, std::size_t len,
                                    ImageData& outImage, ErrorLog* log = nullptr);

    // Loads PNG from filesystem with path safety + bounded file size check
    static Result loadPngFile(const char* path, ImageData& outImage, ErrorLog* log = nullptr);

    // Generates a crisp procedural fallback cover/icon card when asset loading fails or file is missing
    static ImageData generateFallbackCover(const char* titleId, Color primary, Color secondary,
                                           u32 width = 160, u32 height = 160);
};

struct CachedTexture {
    std::string key;
    std::string sourcePath;
    ImageData image;
    Color fallbackPrimary{};
    Color fallbackSecondary{};
    u64 lastUsedTick{0};
    bool loadPending{false};
    bool loadAttempted{false};
};

class TextureCache {
public:
    static constexpr std::size_t kMaxEntries = 32;
    static constexpr std::size_t kMaxTotalBytes = 24u * 1024u * 1024u; // 24 MiB RSX/XDR cap

    TextureCache() noexcept = default;
    ~TextureCache() noexcept { clear(); }

    void clear() noexcept;

    // Requests a texture; immediately returns a lightweight fallback and queues lazy disk load
    const ImageData& getOrQueueCover(const std::string& key,
                                     const std::string& filePath,
                                     const char* titleId,
                                     Color primary,
                                     Color secondary);

    // Processes up to maxPerFrame queued PNG disk loads cleanly without stalling 60 FPS UI
    std::size_t stepLazyLoads(std::size_t maxPerFrame, ErrorLog* log = nullptr);

    std::size_t entryCount() const noexcept { return m_entries.size(); }
    std::size_t totalBytes() const noexcept { return m_totalBytes; }
    std::size_t pendingCount() const noexcept;

private:
    void evictIfNeeded(std::size_t incomingBytes) noexcept;
    void recomputeTotalBytes() noexcept;

    std::vector<CachedTexture> m_entries;
    std::size_t m_totalBytes{0};
    u64 m_tick{0};
};

} // namespace nexus
