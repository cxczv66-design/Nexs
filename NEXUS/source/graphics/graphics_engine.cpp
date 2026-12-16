#include "graphics_engine.hpp"
#include "font_atlas.hpp"
#include "../core/nexus_error.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <malloc.h>
#include <sysutil/video.h>
#include <unistd.h>
#endif

namespace nexus {

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
namespace {

template <typename Fn>
auto callRsxInit(Fn fn, gcmContextData** outCtx, u32 cmdSize, u32 ioSize, void* hostAddr, int)
    -> decltype(fn(outCtx, cmdSize, ioSize, hostAddr), bool()) {
    return fn(outCtx, cmdSize, ioSize, hostAddr) == 0 && *outCtx != nullptr;
}

template <typename Fn>
auto callRsxInit(Fn fn, gcmContextData** outCtx, u32 cmdSize, u32 ioSize, void* hostAddr, long)
    -> decltype(fn(cmdSize, ioSize, hostAddr), bool()) {
    *outCtx = fn(cmdSize, ioSize, hostAddr);
    return *outCtx != nullptr;
}

} // namespace
#endif

GraphicsEngine::~GraphicsEngine() noexcept {
    shutdown();
}

Result GraphicsEngine::init(PreferredVideoMode mode, ErrorLog* log) noexcept {
    if (m_initialized) {
        return Result::fail(ErrorCode::AlreadyInitialized);
    }

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    videoState state{};
    if (videoGetState(0, 0, &state) != 0) {
        if (log) {
            log->push(ErrorSeverity::Critical, ErrorCode::VideoInitFailed, "graphics",
                      "videoGetState failed.");
        }
        return Result::fail(ErrorCode::VideoInitFailed);
    }

    // Choose 1080p or 720p based on user config and hardware capabilities
    u32 targetResId = VIDEO_RESOLUTION_720;
    if (mode == PreferredVideoMode::Mode1080p) {
        targetResId = VIDEO_RESOLUTION_1080;
    } else if (mode == PreferredVideoMode::Auto) {
        targetResId = (state.displayMode.resolution == VIDEO_RESOLUTION_1080)
                          ? VIDEO_RESOLUTION_1080
                          : VIDEO_RESOLUTION_720;
    }

    videoResolution res{};
    if (videoGetResolution(targetResId, &res) != 0) {
        targetResId = VIDEO_RESOLUTION_720;
        if (videoGetResolution(targetResId, &res) != 0) {
            if (log) {
                log->push(ErrorSeverity::Critical, ErrorCode::VideoInitFailed, "graphics",
                          "videoGetResolution fallback to 720p failed.");
            }
            return Result::fail(ErrorCode::VideoInitFailed);
        }
    }

    videoConfiguration vconfig{};
    std::memset(&vconfig, 0, sizeof(vconfig));
    vconfig.resolution = targetResId;
    vconfig.format = VIDEO_BUFFER_FORMAT_XRGB;
    vconfig.pitch = res.width * 4;
    vconfig.aspect = VIDEO_ASPECT_16_9;

    if (videoConfigure(0, &vconfig, nullptr, 0) != 0) {
        if (targetResId != VIDEO_RESOLUTION_720) {
            targetResId = VIDEO_RESOLUTION_720;
            if (videoGetResolution(targetResId, &res) == 0) {
                std::memset(&vconfig, 0, sizeof(vconfig));
                vconfig.resolution = targetResId;
                vconfig.format = VIDEO_BUFFER_FORMAT_XRGB;
                vconfig.pitch = res.width * 4;
                vconfig.aspect = VIDEO_ASPECT_16_9;
                if (videoConfigure(0, &vconfig, nullptr, 0) != 0) {
                    if (log) {
                        log->push(ErrorSeverity::Critical, ErrorCode::VideoInitFailed, "graphics",
                                  "videoConfigure fallback to 720p failed.");
                    }
                    return Result::fail(ErrorCode::VideoInitFailed);
                }
            } else {
                return Result::fail(ErrorCode::VideoInitFailed);
            }
        } else {
            if (log) {
                log->push(ErrorSeverity::Critical, ErrorCode::VideoInitFailed, "graphics",
                          "videoConfigure failed.");
            }
            return Result::fail(ErrorCode::VideoInitFailed);
        }
    }

    videoGetState(0, 0, &state);
    gcmSetFlipMode(GCM_FLIP_VSYNC);

    // 1 MiB RSX FIFO command buffer in XDR memory (aligned to 1 MiB)
    constexpr u32 kHostSize = 1024u * 1024u;
    constexpr u32 kCmdSize = 64u * 1024u;
    m_hostAddr = memalign(1024u * 1024u, kHostSize);
    if (!m_hostAddr) {
        return Result::fail(ErrorCode::OutOfMemory);
    }

    if (!callRsxInit(&rsxInit, &m_context, kCmdSize, kHostSize, m_hostAddr, 0)) {
        std::free(m_hostAddr);
        m_hostAddr = nullptr;
        m_context = nullptr;
        if (log) {
            log->push(ErrorSeverity::Critical, ErrorCode::RsxInitFailed, "graphics",
                      "rsxInit failed.");
        }
        return Result::fail(ErrorCode::RsxInitFailed);
    }

    m_display.width = res.width;
    m_display.height = res.height;
    m_display.pitch = res.width * 4;
    m_display.is1080p = (res.width >= 1920);

    const u32 bufSize = m_display.pitch * m_display.height;
    for (u32 i = 0; i < 2; ++i) {
        m_buffers[i] = static_cast<u32*>(rsxMemalign(64, bufSize));
        if (!m_buffers[i]) {
            cleanupResources();
            return Result::fail(ErrorCode::OutOfMemory);
        }
        std::memset(m_buffers[i], 0, bufSize);
        if (rsxAddressToOffset(m_buffers[i], &m_offsets[i]) != 0) {
            cleanupResources();
            return Result::fail(ErrorCode::RsxInitFailed);
        }
        gcmSetDisplayBuffer(i, m_offsets[i], m_display.pitch, m_display.width, m_display.height);
    }

    // Cached XDR shadow buffer avoids slow uncached GDDR3 VRAM reads during alpha blending
    m_shadowBuffer.assign(static_cast<std::size_t>(m_display.width) * m_display.height, 0);
    gcmResetFlipStatus();
    m_currentBuffer = 0;
    m_activeBuffer = m_shadowBuffer.data();
    m_initialized = true;
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "graphics",
                  m_display.is1080p ? "RSX initialized at 1920x1080" : "RSX initialized at 1280x720");
    }
    return Result::success();
#else
    if (mode == PreferredVideoMode::Mode1080p) {
        m_display = DisplayInfo{1920, 1080, 1920 * 4, true};
    } else {
        m_display = DisplayInfo{1280, 720, 1280 * 4, false};
    }
    const std::size_t pixelCount = static_cast<std::size_t>(m_display.width) * m_display.height;
    m_hostBuffers[0].assign(pixelCount, 0);
    m_hostBuffers[1].assign(pixelCount, 0);
    m_shadowBuffer.assign(pixelCount, 0);
    m_currentBuffer = 0;
    m_activeBuffer = m_shadowBuffer.data();
    m_initialized = true;
    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "graphics",
                  "Host framebuffer initialized.");
    }
    return Result::success();
#endif
}

void GraphicsEngine::cleanupResources() noexcept {
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    if (m_context) {
        rsxFinish(m_context, 0);
    }
    for (u32 i = 0; i < 2; ++i) {
        if (m_buffers[i]) {
            rsxFree(m_buffers[i]);
            m_buffers[i] = nullptr;
            m_offsets[i] = 0;
        }
    }
    if (m_hostAddr) {
        std::free(m_hostAddr);
        m_hostAddr = nullptr;
    }
    m_context = nullptr;
#else
    m_hostBuffers[0].clear();
    m_hostBuffers[1].clear();
#endif

    m_shadowBuffer.clear();
    m_backdropCache.clear();
    m_backdropCacheValid = false;
    m_activeBuffer = nullptr;
    m_initialized = false;
}

void GraphicsEngine::shutdown() noexcept {
    if (!m_initialized) return;
    cleanupResources();
}

void GraphicsEngine::beginFrame() noexcept {
    if (!m_initialized) return;
    m_activeBuffer = m_shadowBuffer.data();
    m_hasScissor = false;
}

void GraphicsEngine::endFrameAndFlip() noexcept {
    if (!m_initialized) return;
    m_hasScissor = false;
    const std::size_t bufBytes = static_cast<std::size_t>(m_display.pitch) * m_display.height;
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    // Wait until any prior flip settles before overwriting back buffer
    u32 spins = 0;
    while (gcmGetFlipStatus() != 0 && spins < 5000) {
        usleep(100);
        ++spins;
    }
    std::memcpy(m_buffers[m_currentBuffer], m_shadowBuffer.data(), bufBytes);
    gcmResetFlipStatus();
    if (gcmSetFlip(m_context, m_currentBuffer) == 0) {
        rsxFlushBuffer(m_context);
        gcmSetWaitFlip(m_context);
    }
#else
    if (!m_hostBuffers[m_currentBuffer].empty()) {
        std::memcpy(m_hostBuffers[m_currentBuffer].data(), m_shadowBuffer.data(), bufBytes);
    }
#endif
    m_currentBuffer ^= 1u;
}

void GraphicsEngine::setScissor(Rect rect) noexcept {
    const i32 x0 = std::max<i32>(0, rect.x);
    const i32 y0 = std::max<i32>(0, rect.y);
    const i32 x1 = std::min<i32>(static_cast<i32>(m_display.width), rect.x + rect.w);
    const i32 y1 = std::min<i32>(static_cast<i32>(m_display.height), rect.y + rect.h);
    m_scissor = Rect{x0, y0, std::max<i32>(0, x1 - x0), std::max<i32>(0, y1 - y0)};
    m_hasScissor = true;
}

void GraphicsEngine::clearScissor() noexcept {
    m_hasScissor = false;
}

bool GraphicsEngine::clipRectToBounds(Rect rect, i32& x0, i32& y0, i32& x1, i32& y1) const noexcept {
    if (rect.w <= 0 || rect.h <= 0) return false;
    x0 = std::max<i32>(0, rect.x);
    y0 = std::max<i32>(0, rect.y);
    x1 = std::min<i32>(static_cast<i32>(m_display.width), rect.x + rect.w);
    y1 = std::min<i32>(static_cast<i32>(m_display.height), rect.y + rect.h);
    if (m_hasScissor) {
        x0 = std::max<i32>(x0, m_scissor.x);
        y0 = std::max<i32>(y0, m_scissor.y);
        x1 = std::min<i32>(x1, m_scissor.x + m_scissor.w);
        y1 = std::min<i32>(y1, m_scissor.y + m_scissor.h);
    }
    return x0 < x1 && y0 < y1;
}

Rect GraphicsEngine::safeAreaRect(u8 overscanPercent) const noexcept {
    const u8 clamped = (overscanPercent > 10) ? 10 : overscanPercent;
    const i32 padX = static_cast<i32>((m_display.width * clamped) / 100u);
    const i32 padY = static_cast<i32>((m_display.height * clamped) / 100u);
    return Rect{
        padX,
        padY,
        static_cast<i32>(m_display.width) - 2 * padX,
        static_cast<i32>(m_display.height) - 2 * padY
    };
}

Color GraphicsEngine::blendXrgb(Color bg, Color fg) noexcept {
    if (fg.a == 255) return fg;
    if (fg.a == 0) return bg;
    const u32 alpha = fg.a;
    const u32 invAlpha = 255u - alpha;
    return Color{
        static_cast<u8>((fg.r * alpha + bg.r * invAlpha) / 255u),
        static_cast<u8>((fg.g * alpha + bg.g * invAlpha) / 255u),
        static_cast<u8>((fg.b * alpha + bg.b * invAlpha) / 255u),
        255
    };
}

Color GraphicsEngine::scaleColorBrightness(Color c, u8 brightnessPercent) noexcept {
    if (brightnessPercent >= 100) return c;
    const u8 pct = (brightnessPercent < 30) ? 30 : brightnessPercent;
    return Color{
        static_cast<u8>((static_cast<u32>(c.r) * pct) / 100u),
        static_cast<u8>((static_cast<u32>(c.g) * pct) / 100u),
        static_cast<u8>((static_cast<u32>(c.b) * pct) / 100u),
        c.a
    };
}

void GraphicsEngine::putPixelBlended(i32 x, i32 y, Color color) noexcept {
    if (!m_activeBuffer) return;
    if (x < 0 || y < 0 || x >= static_cast<i32>(m_display.width) || y >= static_cast<i32>(m_display.height)) {
        return;
    }
    if (m_hasScissor) {
        if (x < m_scissor.x || y < m_scissor.y ||
            x >= m_scissor.x + m_scissor.w || y >= m_scissor.y + m_scissor.h) {
            return;
        }
    }
    const std::size_t idx = static_cast<std::size_t>(y) * m_display.width + static_cast<std::size_t>(x);
    if (color.a == 255) {
        m_activeBuffer[idx] = color.toXrgb();
        return;
    }
    if (color.a == 0) return;

    const u32 dst = m_activeBuffer[idx];
    const Color bg{
        static_cast<u8>((dst >> 16) & 0xFFu),
        static_cast<u8>((dst >> 8) & 0xFFu),
        static_cast<u8>(dst & 0xFFu),
        255
    };
    m_activeBuffer[idx] = blendXrgb(bg, color).toXrgb();
}

void GraphicsEngine::drawAlphaPixel(i32 x, i32 y, Color color, u8 coverage) noexcept {
    if (coverage == 0) return;
    if (coverage == 255) {
        putPixelBlended(x, y, color);
        return;
    }
    Color scaled = color;
    scaled.a = static_cast<u8>((static_cast<u32>(color.a) * coverage) / 255u);
    putPixelBlended(x, y, scaled);
}

void GraphicsEngine::clearBackdrop() noexcept {
    clearCinematicBackdrop(Color{5, 8, 20, 255},
                           Color{14, 15, 36, 255},
                           Color{0, 212, 255, 220},
                           Color{139, 92, 246, 190},
                           Color{0, 212, 255, 48},
                           false);
}

void GraphicsEngine::clearGradientBackdrop(Color top, Color bottom,
                                           Color topAccent, Color bottomAccent,
                                           bool drawGrid) noexcept {
    clearCinematicBackdrop(top, bottom, topAccent, bottomAccent,
                           Color{topAccent.r, topAccent.g, topAccent.b, 40}, drawGrid);
}

void GraphicsEngine::clearCinematicBackdrop(Color top, Color bottom,
                                            Color topAccent, Color bottomAccent,
                                            Color ambientSpotlight, bool drawGrid) noexcept {
    if (!m_activeBuffer) return;
    const std::size_t pixelCount = static_cast<std::size_t>(m_display.width) * m_display.height;
    if (pixelCount == 0) return;

    const BackdropCacheKey key{
        m_display.width,
        m_display.height,
        top.toXrgb(),
        bottom.toXrgb(),
        topAccent.toXrgb(),
        bottomAccent.toXrgb(),
        ambientSpotlight.toXrgb(),
        ambientSpotlight.a,
        drawGrid
    };

    if (!m_backdropCacheValid || !(m_backdropKey == key) || m_backdropCache.size() != pixelCount) {
        m_backdropCache.resize(pixelCount);
        const i32 w = static_cast<i32>(m_display.width);
        const i32 h = static_cast<i32>(m_display.height);
        const i32 denom = (h > 1) ? (h - 1) : 1;
        const i32 gridStep = m_display.is1080p ? 64 : 48;

        // Ambient OmniDash/LiftOff upper-right spotlight + lower-left purple counter-glow
        const i32 spotCx = (w * 68) / 100;
        const i32 spotCy = (h * 26) / 100;
        const i64 spotRadSq = static_cast<i64>((w * 52) / 100) * static_cast<i64>((w * 52) / 100);
        const u32 spotStrength = ambientSpotlight.a;

        const i32 secCx = (w * 16) / 100;
        const i32 secCy = (h * 84) / 100;
        const i64 secRadSq = static_cast<i64>((w * 42) / 100) * static_cast<i64>((w * 42) / 100);

        for (i32 y = 0; y < h; ++y) {
            const i32 baseR = static_cast<i32>(top.r) + ((static_cast<i32>(bottom.r) - top.r) * y) / denom;
            const i32 baseG = static_cast<i32>(top.g) + ((static_cast<i32>(bottom.g) - top.g) * y) / denom;
            const i32 baseB = static_cast<i32>(top.b) + ((static_cast<i32>(bottom.b) - top.b) * y) / denom;
            const bool gridRow = drawGrid && ((y % gridStep) == 0);
            const i64 dySpot = static_cast<i64>(y - spotCy);
            const i64 dySpotSq = dySpot * dySpot;
            const i64 dySec = static_cast<i64>(y - secCy);
            const i64 dySecSq = dySec * dySec;

            u32* row = m_backdropCache.data() + static_cast<std::size_t>(y) * m_display.width;
            for (i32 x = 0; x < w; ++x) {
                i32 r = baseR;
                i32 g = baseG;
                i32 b = baseB;

                if (spotStrength > 0 && spotRadSq > 0) {
                    const i64 dx = static_cast<i64>(x - spotCx);
                    const i64 d2 = dx * dx + dySpotSq;
                    if (d2 < spotRadSq) {
                        const i64 falloff = ((spotRadSq - d2) * 255) / spotRadSq;
                        const u32 alpha = static_cast<u32>((falloff * spotStrength) / 255);
                        r += static_cast<i32>((static_cast<u32>(ambientSpotlight.r) * alpha) / 420u);
                        g += static_cast<i32>((static_cast<u32>(ambientSpotlight.g) * alpha) / 420u);
                        b += static_cast<i32>((static_cast<u32>(ambientSpotlight.b) * alpha) / 420u);
                    }
                }

                if (secRadSq > 0) {
                    const i64 dx2 = static_cast<i64>(x - secCx);
                    const i64 d22 = dx2 * dx2 + dySecSq;
                    if (d22 < secRadSq) {
                        const i64 falloff2 = ((secRadSq - d22) * 140) / secRadSq;
                        r += static_cast<i32>((static_cast<u32>(bottomAccent.r) * static_cast<u32>(falloff2)) / 1000u);
                        g += static_cast<i32>((static_cast<u32>(bottomAccent.g) * static_cast<u32>(falloff2)) / 1000u);
                        b += static_cast<i32>((static_cast<u32>(bottomAccent.b) * static_cast<u32>(falloff2)) / 1000u);
                    }
                }

                if (gridRow || (drawGrid && ((x % gridStep) == 0))) {
                    r += static_cast<i32>(topAccent.r / 14);
                    g += static_cast<i32>(topAccent.g / 14);
                    b += static_cast<i32>(topAccent.b / 14);
                }

                r = std::min<i32>(255, std::max<i32>(0, r));
                g = std::min<i32>(255, std::max<i32>(0, g));
                b = std::min<i32>(255, std::max<i32>(0, b));
                row[x] = (static_cast<u32>(r) << 16) | (static_cast<u32>(g) << 8) | static_cast<u32>(b);
            }
        }

        // Crisp neon top & bottom accent hairlines
        const u32 topPx = topAccent.toXrgb();
        const u32 botPx = bottomAccent.toXrgb();
        for (i32 y = 0; y < 2 && y < h; ++y) {
            u32* rTop = m_backdropCache.data() + static_cast<std::size_t>(y) * m_display.width;
            u32* rBot = m_backdropCache.data() + static_cast<std::size_t>(h - 1 - y) * m_display.width;
            for (i32 x = 0; x < w; ++x) {
                rTop[x] = topPx;
                rBot[x] = botPx;
            }
        }

        m_backdropKey = key;
        m_backdropCacheValid = true;
    }

    std::memcpy(m_activeBuffer, m_backdropCache.data(), pixelCount * sizeof(u32));
}

void GraphicsEngine::fillRect(Rect rect, Color color) noexcept {
    if (!m_activeBuffer) return;
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!clipRectToBounds(rect, x0, y0, x1, y1)) return;

    if (color.a == 255) {
        const u32 packed = color.toXrgb();
        for (i32 y = y0; y < y1; ++y) {
            u32* row = m_activeBuffer + static_cast<std::size_t>(y) * m_display.width;
            for (i32 x = x0; x < x1; ++x) {
                row[x] = packed;
            }
        }
    } else if (color.a > 0) {
        const u32 alpha = color.a;
        const u32 invAlpha = 255u - alpha;
        const u32 fgR = color.r * alpha;
        const u32 fgG = color.g * alpha;
        const u32 fgB = color.b * alpha;
        for (i32 y = y0; y < y1; ++y) {
            u32* row = m_activeBuffer + static_cast<std::size_t>(y) * m_display.width;
            for (i32 x = x0; x < x1; ++x) {
                const u32 dst = row[x];
                const u32 r = (fgR + ((dst >> 16) & 0xFFu) * invAlpha) / 255u;
                const u32 g = (fgG + ((dst >> 8) & 0xFFu) * invAlpha) / 255u;
                const u32 b = (fgB + (dst & 0xFFu) * invAlpha) / 255u;
                row[x] = (r << 16) | (g << 8) | b;
            }
        }
    }
}

void GraphicsEngine::fillHorizontalGradientRect(Rect rect, Color left, Color right) noexcept {
    if (!m_activeBuffer) return;
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!clipRectToBounds(rect, x0, y0, x1, y1)) return;
    const i32 denom = std::max<i32>(1, rect.w - 1);

    for (i32 x = x0; x < x1; ++x) {
        const i32 t = x - rect.x;
        const u8 a = static_cast<u8>(static_cast<i32>(left.a) + ((static_cast<i32>(right.a) - left.a) * t) / denom);
        if (a == 0) continue;
        const u8 r = static_cast<u8>(static_cast<i32>(left.r) + ((static_cast<i32>(right.r) - left.r) * t) / denom);
        const u8 g = static_cast<u8>(static_cast<i32>(left.g) + ((static_cast<i32>(right.g) - left.g) * t) / denom);
        const u8 b = static_cast<u8>(static_cast<i32>(left.b) + ((static_cast<i32>(right.b) - left.b) * t) / denom);

        if (a == 255) {
            const u32 packed = (static_cast<u32>(r) << 16) | (static_cast<u32>(g) << 8) | b;
            for (i32 y = y0; y < y1; ++y) {
                m_activeBuffer[static_cast<std::size_t>(y) * m_display.width + x] = packed;
            }
        } else {
            const u32 invA = 255u - a;
            const u32 fgR = static_cast<u32>(r) * a;
            const u32 fgG = static_cast<u32>(g) * a;
            const u32 fgB = static_cast<u32>(b) * a;
            for (i32 y = y0; y < y1; ++y) {
                u32& dstPx = m_activeBuffer[static_cast<std::size_t>(y) * m_display.width + x];
                const u32 dst = dstPx;
                const u32 outR = (fgR + ((dst >> 16) & 0xFFu) * invA) / 255u;
                const u32 outG = (fgG + ((dst >> 8) & 0xFFu) * invA) / 255u;
                const u32 outB = (fgB + (dst & 0xFFu) * invA) / 255u;
                dstPx = (outR << 16) | (outG << 8) | outB;
            }
        }
    }
}

void GraphicsEngine::fillRoundedRect(Rect rect, i32 radius, Color color) noexcept {
    if (!m_activeBuffer || rect.w <= 0 || rect.h <= 0 || color.a == 0) return;
    const i32 maxR = std::min(rect.w, rect.h) / 2;
    const i32 r = std::max<i32>(0, std::min(radius, maxR));
    if (r <= 1) {
        fillRect(rect, color);
        return;
    }

    // Center body + side strips via fast scanline fills, corners via integer circle test
    fillRect(Rect{rect.x + r, rect.y, rect.w - 2 * r, rect.h}, color);
    fillRect(Rect{rect.x, rect.y + r, r, rect.h - 2 * r}, color);
    fillRect(Rect{rect.x + rect.w - r, rect.y + r, r, rect.h - 2 * r}, color);

    const i32 rSq = r * r;
    for (i32 dy = 0; dy < r; ++dy) {
        const i32 yDist = r - dy;
        i32 inset = r;
        for (i32 dx = 0; dx < r; ++dx) {
            const i32 xDist = r - dx;
            if (xDist * xDist + yDist * yDist <= rSq) {
                inset = dx;
                break;
            }
        }
        const i32 span = r - inset;
        if (span > 0) {
            // Top-left & top-right
            fillRect(Rect{rect.x + inset, rect.y + dy, span, 1}, color);
            fillRect(Rect{rect.x + rect.w - r, rect.y + dy, span, 1}, color);
            // Bottom-left & bottom-right
            fillRect(Rect{rect.x + inset, rect.y + rect.h - 1 - dy, span, 1}, color);
            fillRect(Rect{rect.x + rect.w - r, rect.y + rect.h - 1 - dy, span, 1}, color);
        }
    }
}

void GraphicsEngine::fillCircle(i32 cx, i32 cy, i32 radius, Color color) noexcept {
    if (!m_activeBuffer || radius <= 0 || color.a == 0) return;
    const i32 rSq = radius * radius;
    for (i32 dy = -radius; dy <= radius; ++dy) {
        const i32 rem = rSq - dy * dy;
        if (rem < 0) continue;
        i32 dx = 0;
        while ((dx + 1) * (dx + 1) <= rem) {
            ++dx;
        }
        fillRect(Rect{cx - dx, cy + dy, 2 * dx + 1, 1}, color);
    }
}

void GraphicsEngine::drawRectOutline(Rect rect, i32 thickness, Color color) noexcept {
    if (thickness <= 0 || rect.w <= 0 || rect.h <= 0) return;
    fillRect(Rect{rect.x, rect.y, rect.w, thickness}, color);
    fillRect(Rect{rect.x, rect.y + rect.h - thickness, rect.w, thickness}, color);
    fillRect(Rect{rect.x, rect.y + thickness, thickness, rect.h - 2 * thickness}, color);
    fillRect(Rect{rect.x + rect.w - thickness, rect.y + thickness, thickness, rect.h - 2 * thickness}, color);
}

void GraphicsEngine::drawRoundedOutline(Rect rect, i32 radius, i32 thickness, Color color) noexcept {
    if (thickness <= 0 || rect.w <= 0 || rect.h <= 0 || color.a == 0) return;
    const i32 maxR = std::min(rect.w, rect.h) / 2;
    const i32 r = std::max<i32>(0, std::min(radius, maxR));
    if (r <= 1) {
        drawRectOutline(rect, thickness, color);
        return;
    }

    // Straight edge segments
    fillRect(Rect{rect.x + r, rect.y, rect.w - 2 * r, thickness}, color);
    fillRect(Rect{rect.x + r, rect.y + rect.h - thickness, rect.w - 2 * r, thickness}, color);
    fillRect(Rect{rect.x, rect.y + r, thickness, rect.h - 2 * r}, color);
    fillRect(Rect{rect.x + rect.w - thickness, rect.y + r, thickness, rect.h - 2 * r}, color);

    // Rounded corner arcs
    const i32 outerSq = r * r;
    const i32 innerR = std::max<i32>(0, r - thickness);
    const i32 innerSq = innerR * innerR;
    for (i32 dy = 0; dy < r; ++dy) {
        const i32 yDist = r - dy;
        for (i32 dx = 0; dx < r; ++dx) {
            const i32 xDist = r - dx;
            const i32 d2 = xDist * xDist + yDist * yDist;
            if (d2 <= outerSq && d2 >= innerSq) {
                putPixelBlended(rect.x + dx, rect.y + dy, color);
                putPixelBlended(rect.x + rect.w - 1 - dx, rect.y + dy, color);
                putPixelBlended(rect.x + dx, rect.y + rect.h - 1 - dy, color);
                putPixelBlended(rect.x + rect.w - 1 - dx, rect.y + rect.h - 1 - dy, color);
            }
        }
    }
}

void GraphicsEngine::drawDropShadow(Rect rect, i32 radius, i32 spread, u8 maxAlpha) noexcept {
    if (!m_activeBuffer || spread <= 0 || maxAlpha == 0) return;
    const i32 steps = std::min<i32>(3, spread);
    for (i32 i = steps; i >= 1; --i) {
        const i32 pad = (spread * i) / steps;
        const u8 alpha = static_cast<u8>((static_cast<u32>(maxAlpha) * static_cast<u32>(steps + 1 - i)) /
                                         static_cast<u32>(steps * 2));
        fillRoundedRect(Rect{rect.x - pad, rect.y - pad / 2 + 4, rect.w + 2 * pad, rect.h + 2 * pad},
                        radius + pad, Color{2, 4, 12, alpha});
    }
}

void GraphicsEngine::drawGlassPanel(Rect rect, Color fill, Color border, bool focused) noexcept {
    fillRect(rect, fill);
    drawRectOutline(rect, focused ? 2 : 1, border);
    if (focused) {
        drawFocusGlow(rect, Color{border.r, border.g, border.b, 110});
    }
}

void GraphicsEngine::drawRoundedPanel(Rect rect, i32 radius, Color fill, Color border,
                                      bool focused, Color glowColor) noexcept {
    if (focused) {
        Color outerGlow = glowColor;
        outerGlow.a = static_cast<u8>(glowColor.a / 2);
        drawRoundedOutline(Rect{rect.x - 4, rect.y - 4, rect.w + 8, rect.h + 8},
                           radius + 3, 2, outerGlow);
    }
    fillRoundedRect(rect, radius, fill);
    drawRoundedOutline(rect, radius, focused ? 2 : 1, border);
    // Subtle top specular hairline for glass depth
    if (rect.w > radius * 2 + 12 && rect.h > 12) {
        fillRect(Rect{rect.x + radius + 4, rect.y + 1, rect.w - 2 * radius - 8, 1},
                 Color{255, 255, 255, focused ? static_cast<u8>(72) : static_cast<u8>(28)});
    }
    if (focused) {
        drawFocusGlow(rect, glowColor);
    }
}

void GraphicsEngine::drawFocusGlow(Rect rect, Color neonColor) noexcept {
    drawRectOutline(Rect{rect.x - 2, rect.y - 2, rect.w + 4, rect.h + 4}, 1, neonColor);
    // Corner accent brackets
    const Color corner{neonColor.r, neonColor.g, neonColor.b, 255};
    fillRect(Rect{rect.x - 3, rect.y - 3, 14, 3}, corner);
    fillRect(Rect{rect.x - 3, rect.y - 3, 3, 14}, corner);
    fillRect(Rect{rect.x + rect.w - 11, rect.y + rect.h, 14, 3}, corner);
    fillRect(Rect{rect.x + rect.w, rect.y + rect.h - 11, 3, 14}, corner);
}

void GraphicsEngine::blitArgbImage(Rect dst, const u32* argbPixels, u32 srcW, u32 srcH, u8 globalAlpha) noexcept {
    if (!m_activeBuffer || !argbPixels || srcW == 0 || srcH == 0 || globalAlpha == 0) return;
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!clipRectToBounds(dst, x0, y0, x1, y1)) return;

    const u64 stepX = (static_cast<u64>(srcW) << 16) / static_cast<u32>(dst.w);
    const u64 stepY = (static_cast<u64>(srcH) << 16) / static_cast<u32>(dst.h);
    const u64 startFx = static_cast<u64>(x0 - dst.x) * stepX;

    for (i32 y = y0; y < y1; ++y) {
        u32 sy = static_cast<u32>((static_cast<u64>(y - dst.y) * stepY) >> 16);
        if (sy >= srcH) sy = srcH - 1;
        const u32* srcRow = argbPixels + static_cast<std::size_t>(sy) * srcW;
        u32* dstRow = m_activeBuffer + static_cast<std::size_t>(y) * m_display.width;
        u64 fx = startFx;
        for (i32 x = x0; x < x1; ++x) {
            u32 sx = static_cast<u32>(fx >> 16);
            if (sx >= srcW) sx = srcW - 1;
            fx += stepX;

            const u32 px = srcRow[sx];
            const u8 srcA = static_cast<u8>((px >> 24) & 0xFFu);
            if (srcA == 0) continue;
            const u8 a = (globalAlpha == 255)
                             ? srcA
                             : static_cast<u8>((static_cast<u32>(srcA) * globalAlpha) / 255u);
            if (a == 0) continue;
            if (a == 255) {
                dstRow[x] = px & 0x00FFFFFFu;
            } else {
                const u32 invA = 255u - a;
                const u32 bgPx = dstRow[x];
                const u32 r = (((px >> 16) & 0xFFu) * a + ((bgPx >> 16) & 0xFFu) * invA) / 255u;
                const u32 g = (((px >> 8) & 0xFFu) * a + ((bgPx >> 8) & 0xFFu) * invA) / 255u;
                const u32 b = ((px & 0xFFu) * a + (bgPx & 0xFFu) * invA) / 255u;
                dstRow[x] = (r << 16) | (g << 8) | b;
            }
        }
    }
}

void GraphicsEngine::blitRoundedArgbImage(Rect dst, i32 radius, const u32* argbPixels,
                                          u32 srcW, u32 srcH, u8 globalAlpha) noexcept {
    if (!m_activeBuffer || !argbPixels || srcW == 0 || srcH == 0 || globalAlpha == 0) return;
    const i32 maxR = std::min(dst.w, dst.h) / 2;
    const i32 r = std::max<i32>(0, std::min(radius, maxR));
    if (r <= 1) {
        blitArgbImage(dst, argbPixels, srcW, srcH, globalAlpha);
        return;
    }

    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!clipRectToBounds(dst, x0, y0, x1, y1)) return;

    const u64 stepX = (static_cast<u64>(srcW) << 16) / static_cast<u32>(dst.w);
    const u64 stepY = (static_cast<u64>(srcH) << 16) / static_cast<u32>(dst.h);
    const i32 rSq = r * r;

    for (i32 y = y0; y < y1; ++y) {
        const i32 localY = y - dst.y;
        i32 inset = 0;
        if (localY < r) {
            const i32 yDist = r - localY;
            for (i32 dx = 0; dx < r; ++dx) {
                const i32 xDist = r - dx;
                if (xDist * xDist + yDist * yDist <= rSq) {
                    inset = dx;
                    break;
                }
                if (dx + 1 == r) inset = r;
            }
        } else if (localY >= dst.h - r) {
            const i32 yDist = localY - (dst.h - 1 - r);
            for (i32 dx = 0; dx < r; ++dx) {
                const i32 xDist = r - dx;
                if (xDist * xDist + yDist * yDist <= rSq) {
                    inset = dx;
                    break;
                }
                if (dx + 1 == r) inset = r;
            }
        }

        const i32 rowX0 = std::max<i32>(x0, dst.x + inset);
        const i32 rowX1 = std::min<i32>(x1, dst.x + dst.w - inset);
        if (rowX0 >= rowX1) continue;

        u32 sy = static_cast<u32>((static_cast<u64>(localY) * stepY) >> 16);
        if (sy >= srcH) sy = srcH - 1;
        const u32* srcRow = argbPixels + static_cast<std::size_t>(sy) * srcW;
        u32* dstRow = m_activeBuffer + static_cast<std::size_t>(y) * m_display.width;
        u64 fx = static_cast<u64>(rowX0 - dst.x) * stepX;

        for (i32 x = rowX0; x < rowX1; ++x) {
            u32 sx = static_cast<u32>(fx >> 16);
            if (sx >= srcW) sx = srcW - 1;
            fx += stepX;

            const u32 px = srcRow[sx];
            const u8 srcA = static_cast<u8>((px >> 24) & 0xFFu);
            if (srcA == 0) continue;
            const u8 a = (globalAlpha == 255)
                             ? srcA
                             : static_cast<u8>((static_cast<u32>(srcA) * globalAlpha) / 255u);
            if (a == 0) continue;
            if (a == 255) {
                dstRow[x] = px & 0x00FFFFFFu;
            } else {
                const u32 invA = 255u - a;
                const u32 bgPx = dstRow[x];
                const u32 outR = (((px >> 16) & 0xFFu) * a + ((bgPx >> 16) & 0xFFu) * invA) / 255u;
                const u32 outG = (((px >> 8) & 0xFFu) * a + ((bgPx >> 8) & 0xFFu) * invA) / 255u;
                const u32 outB = ((px & 0xFFu) * a + (bgPx & 0xFFu) * invA) / 255u;
                dstRow[x] = (outR << 16) | (outG << 8) | outB;
            }
        }
    }
}

i32 GraphicsEngine::measureTextWidth(const std::vector<u32>& visualCodepoints, i32 scale) noexcept {
    if (visualCodepoints.empty() || scale <= 0) return 0;
    return static_cast<i32>(visualCodepoints.size()) * 8 * scale;
}

void GraphicsEngine::drawVisualText(i32 x, i32 y, i32 scale, Color color,
                                    const std::vector<u32>& visualCodepoints) noexcept {
    if (!m_activeBuffer || scale <= 0) return;
    i32 penX = x;
    for (u32 cp : visualCodepoints) {
        const GlyphBitmap glyph = lookupGlyph(cp);
        for (i32 row = 0; row < 12; ++row) {
            const u8 bits = glyph.rows[row];
            if (bits == 0) continue;
            for (i32 col = 0; col < 8; ++col) {
                if ((bits & (0x80u >> col)) != 0) {
                    if (scale == 1) {
                        putPixelBlended(penX + col, y + row, color);
                    } else {
                        fillRect(Rect{penX + col * scale, y + row * scale, scale, scale}, color);
                    }
                }
            }
        }
        penX += 8 * scale;
    }
}

void GraphicsEngine::drawAlignedText(Rect bounds, i32 scale, Color color,
                                     const std::vector<u32>& visualCodepoints,
                                     bool rightToLeft) noexcept {
    const i32 textW = measureTextWidth(visualCodepoints, scale);
    const i32 textH = 12 * scale;
    const i32 drawY = bounds.y + std::max<i32>(0, (bounds.h - textH) / 2);
    const i32 drawX = rightToLeft ? (bounds.x + bounds.w - textW) : bounds.x;
    drawVisualText(drawX, drawY, scale, color, visualCodepoints);
}

} // namespace nexus
