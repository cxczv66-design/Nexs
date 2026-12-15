#pragma once

#include <cstddef>
#include <cstdint>

namespace nexus {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

// PS3 XRGB8 pixel format: 0x00RRGGBB (Alpha stored separately in ARGB8 helpers)
struct Color {
    u8 r;
    u8 g;
    u8 b;
    u8 a;

    constexpr u32 toXrgb() const noexcept {
        return (static_cast<u32>(r) << 16) |
               (static_cast<u32>(g) << 8)  |
               static_cast<u32>(b);
    }

    constexpr u32 toArgb() const noexcept {
        return (static_cast<u32>(a) << 24) |
               (static_cast<u32>(r) << 16) |
               (static_cast<u32>(g) << 8)  |
               static_cast<u32>(b);
    }
};

struct Rect {
    i32 x;
    i32 y;
    i32 w;
    i32 h;
};

struct Point {
    i32 x;
    i32 y;
};

enum class ErrorCode : u32 {
    Ok = 0,
    InvalidArgument = 1,
    NotInitialized = 2,
    AlreadyInitialized = 3,
    OutOfMemory = 4,
    IoOpenFailed = 10,
    IoReadFailed = 11,
    IoWriteFailed = 12,
    IoTooLarge = 13,
    SecurityPathBlocked = 20,
    SecurityFlashWriteDenied = 21,
    ParseError = 30,
    VideoInitFailed = 40,
    RsxInitFailed = 41,
    PadInitFailed = 50,
    NetworkInitFailed = 60,
    NetworkOffline = 61,
    NetworkTimeout = 62,
    NetworkCancelled = 63,
    DnsFailed = 64,
    HttpError = 65,
    TlsVerificationFailed = 66,
    InvalidUrl = 67,
    ChecksumMismatch = 68,
    DiskFull = 69,
    PkgInvalidHeader = 70,
    PkgTruncated = 71,
    PkgDuplicateRequest = 72,
    InsufficientStorage = 73,
    SourceUnavailable = 74,
    NotImplemented = 90,
    UnsupportedEnvironment = 91
};

struct Result {
    ErrorCode code;

    constexpr bool ok() const noexcept { return code == ErrorCode::Ok; }
    static constexpr Result success() noexcept { return Result{ErrorCode::Ok}; }
    static constexpr Result fail(ErrorCode c) noexcept { return Result{c}; }
};

enum CapabilityFlags : u32 {
    CAP_NONE          = 0u,
    CAP_HDD0_READ     = 1u << 0,
    CAP_HDD0_WRITE    = 1u << 1,
    CAP_USB_ACCESS    = 1u << 2,
    CAP_BDVD_READ     = 1u << 3,
    CAP_NETWORK_HTTP  = 1u << 4,
    CAP_PKG_INSTALL   = 1u << 5,
    CAP_TEMP_READ     = 1u << 6,
    CAP_FAN_CONTROL   = 1u << 7,
    CAP_LV2_PEEK_POKE = 1u << 8
};

// Big-endian conversion helpers for PS3 network & binary formats
constexpr u16 readBe16(const u8* p) noexcept {
    return static_cast<u16>((static_cast<u16>(p[0]) << 8) | static_cast<u16>(p[1]));
}

constexpr u32 readBe32(const u8* p) noexcept {
    return (static_cast<u32>(p[0]) << 24) |
           (static_cast<u32>(p[1]) << 16) |
           (static_cast<u32>(p[2]) << 8)  |
           static_cast<u32>(p[3]);
}

} // namespace nexus
