#include "param_sfo.hpp"
#include "../../source/compatibility/compat_layer.hpp"
#include "../../source/core/nexus_error.hpp"

#include <cstdio>
#include <cstring>

namespace nexus {

namespace {

constexpr u16 readLe16(const u8* p) noexcept {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}

constexpr u32 readLe32(const u8* p) noexcept {
    return static_cast<u32>(p[0]) |
           (static_cast<u32>(p[1]) << 8) |
           (static_cast<u32>(p[2]) << 16) |
           (static_cast<u32>(p[3]) << 24);
}

std::string extractBoundedCString(const u8* base, std::size_t maxLen) {
    if (!base || maxLen == 0) return "";
    std::size_t n = 0;
    while (n < maxLen && base[n] != '\0') {
        ++n;
    }
    return std::string(reinterpret_cast<const char*>(base), n);
}

} // namespace

Result ParamSfoParser::parseFromMemory(const u8* data, std::size_t size,
                                       ParamSfoMetadata& outMeta, ErrorLog* log) {
    outMeta = ParamSfoMetadata{};
    if (!data || size < 20) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::ParseError, "sfo",
                      "PARAM.SFO buffer smaller than 20-byte header.");
        }
        return Result::fail(ErrorCode::ParseError);
    }
    if (size > kMaxSfoBytes) {
        return Result::fail(ErrorCode::IoTooLarge);
    }

    // Check magic "\0PSF"
    if (data[0] != 0x00 || data[1] != 'P' || data[2] != 'S' || data[3] != 'F') {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::ParseError, "sfo",
                      "Invalid PARAM.SFO magic header.");
        }
        return Result::fail(ErrorCode::ParseError);
    }

    const u32 keyTableStart = readLe32(data + 8);
    const u32 dataTableStart = readLe32(data + 12);
    const u32 entryCount = readLe32(data + 16);

    const u64 indexEnd = 20ull + static_cast<u64>(entryCount) * 16ull;
    if (entryCount > kMaxEntries ||
        indexEnd > size ||
        keyTableStart < indexEnd ||
        keyTableStart > size ||
        dataTableStart < keyTableStart ||
        dataTableStart > size) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::ParseError, "sfo",
                      "PARAM.SFO table offsets are invalid or out of bounds.");
        }
        return Result::fail(ErrorCode::ParseError);
    }

    for (u32 i = 0; i < entryCount; ++i) {
        const u8* rec = data + 20 + static_cast<std::size_t>(i) * 16;
        const u16 keyOffset = readLe16(rec + 0);
        const u16 dataFmt = readLe16(rec + 2);
        const u32 dataLen = readLe32(rec + 4);
        const u32 dataMaxLen = readLe32(rec + 8);
        const u32 dataOffset = readLe32(rec + 12);

        if (keyOffset >= dataTableStart - keyTableStart) continue;
        const std::size_t absKey = static_cast<std::size_t>(keyTableStart) + keyOffset;
        const std::string key = extractBoundedCString(data + absKey, static_cast<std::size_t>(dataTableStart) - absKey);
        if (key.empty()) continue;

        if (dataOffset >= size - dataTableStart) continue;
        const std::size_t absData = static_cast<std::size_t>(dataTableStart) + dataOffset;
        if (dataLen > dataMaxLen || dataLen > size - absData) {
            continue;
        }

        // UTF-8 string types: 0x0204 (null-terminated) or 0x0004 (unterminated)
        if (dataFmt == 0x0204u || dataFmt == 0x0004u) {
            const std::string val = extractBoundedCString(data + absData, dataLen);
            if (key == "TITLE") outMeta.title = val;
            else if (key == "TITLE_ID") outMeta.titleId = val;
            else if (key == "CATEGORY") outMeta.category = val;
            else if (key == "VERSION") outMeta.version = val;
            else if (key == "APP_VER") outMeta.appVer = val;
        }
    }

    outMeta.valid = !outMeta.title.empty() || !outMeta.titleId.empty();
    return outMeta.valid ? Result::success() : Result::fail(ErrorCode::ParseError);
}

Result ParamSfoParser::parseFile(const char* path, ParamSfoMetadata& outMeta, ErrorLog* log) {
    outMeta = ParamSfoMetadata{};
    if (!CompatibilityLayer::isPathSafeForRead(path)) {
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
    const long len = std::ftell(fp);
    if (len < 20 || static_cast<std::size_t>(len) > kMaxSfoBytes) {
        std::fclose(fp);
        return Result::fail(len < 20 ? ErrorCode::ParseError : ErrorCode::IoTooLarge);
    }
    std::rewind(fp);

    std::vector<u8> buf(static_cast<std::size_t>(len));
    const std::size_t got = std::fread(buf.data(), 1, buf.size(), fp);
    std::fclose(fp);
    if (got != buf.size()) {
        return Result::fail(ErrorCode::IoReadFailed);
    }
    return parseFromMemory(buf.data(), buf.size(), outMeta, log);
}

} // namespace nexus
