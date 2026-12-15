#include "pkg_parser.hpp"
#include "../../source/compatibility/compat_layer.hpp"
#include "../../source/core/nexus_error.hpp"
#include "../../source/network/download_job.hpp"

#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <vector>

namespace nexus {

namespace {

u64 readBe64(const u8* p) noexcept {
    return (static_cast<u64>(readBe32(p)) << 32) | static_cast<u64>(readBe32(p + 4));
}

bool isPrintableAscii(char c) noexcept {
    return c >= 0x20 && c <= 0x7E;
}

std::string extractBaseName(const char* path) {
    if (!path) return "";
    std::string s(path);
    const std::size_t slash = s.find_last_of("/\\");
    return (slash == std::string::npos) ? s : s.substr(slash + 1);
}

PkgContentKind mapContentType(u16 pkgType, u32 rawContentType) noexcept {
    if (pkgType != 0x0001u) {
        if (pkgType == 0x0002u) return PkgContentKind::PspOrMinis;
        return PkgContentKind::UnsupportedType;
    }
    switch (rawContentType) {
        case 0x04u: return PkgContentKind::GameData;
        case 0x05u:
        case 0x0Fu: return PkgContentKind::Ps3GameOrHomebrew;
        case 0x09u: return PkgContentKind::Theme;
        case 0x0Au: return PkgContentKind::UpdateOrPatch;
        case 0x0Eu: return PkgContentKind::PspOrMinis;
        default:    return PkgContentKind::Unknown;
    }
}

} // namespace

bool PkgParser::extractTitleIdFromContentId(const std::string& contentId, std::string& outTitleId) {
    outTitleId.clear();
    // Standard PS3 Content ID: XXYYYY-TTTTNNNNN_NN-SSSSSSSSSSSSSSSS (min 16 chars before '_')
    if (contentId.size() < 16 || contentId[6] != '-') {
        return false;
    }
    for (std::size_t i = 7; i < 16; ++i) {
        const char c = contentId[i];
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (!ok) return false;
    }
    outTitleId = contentId.substr(7, 9);
    return true;
}

const char* PkgParser::validationLocKey(PkgValidationStatus status) noexcept {
    switch (status) {
        case PkgValidationStatus::ValidStructure:        return "pkg_center.val_valid";
        case PkgValidationStatus::MissingOrInaccessible: return "pkg_center.val_missing";
        case PkgValidationStatus::TooSmall:              return "pkg_center.val_too_small";
        case PkgValidationStatus::InvalidHeader:         return "pkg_center.val_invalid_hdr";
        case PkgValidationStatus::Truncated:             return "pkg_center.val_truncated";
        case PkgValidationStatus::SizeMismatch:          return "pkg_center.val_size_mismatch";
        case PkgValidationStatus::TooLarge:              return "pkg_center.val_too_large";
        case PkgValidationStatus::CorruptMetadata:       return "pkg_center.val_corrupt_meta";
        case PkgValidationStatus::ChecksumMismatch:      return "pkg_center.val_checksum_fail";
        default:                                         return "pkg_center.val_invalid_hdr";
    }
}

const char* PkgParser::contentKindLocKey(PkgContentKind kind) noexcept {
    switch (kind) {
        case PkgContentKind::Ps3GameOrHomebrew: return "pkg_center.kind_ps3_app";
        case PkgContentKind::GameData:          return "pkg_center.kind_gamedata";
        case PkgContentKind::Theme:             return "pkg_center.kind_theme";
        case PkgContentKind::UpdateOrPatch:     return "pkg_center.kind_update";
        case PkgContentKind::PspOrMinis:        return "pkg_center.kind_psp_minis";
        case PkgContentKind::UnsupportedType:   return "pkg_center.kind_unsupported";
        case PkgContentKind::Unknown:
        default:                                return "pkg_center.kind_unknown";
    }
}

const char* PkgParser::revisionLabel(PkgRevision rev) noexcept {
    switch (rev) {
        case PkgRevision::Debug:  return "Debug PKG (0x0000)";
        case PkgRevision::Retail: return "Retail / NPDRM PKG (0x8000)";
        case PkgRevision::Unknown:
        default:                  return "Unknown Revision";
    }
}

Result PkgParser::parseHeaderMemory(const u8* data,
                                    std::size_t bufSize,
                                    u64 actualFileSize,
                                    PkgInfo& outInfo,
                                    ErrorLog* log) noexcept {
    outInfo.fileSizeBytes = actualFileSize;
    outInfo.signatureStatus = PkgSignatureStatus::UnverifiedStructureOnly;

    if (actualFileSize > kMaxSupportedPkgBytes) {
        outInfo.validationStatus = PkgValidationStatus::TooLarge;
        outInfo.errorCode = ErrorCode::IoTooLarge;
        outInfo.statusDetail = "Package exceeds 16 GiB maximum size limit.";
        return Result::fail(ErrorCode::IoTooLarge);
    }

    if (!data || bufSize < kMinPkgFileBytes || actualFileSize < kMinPkgFileBytes) {
        outInfo.validationStatus = PkgValidationStatus::TooSmall;
        outInfo.errorCode = ErrorCode::PkgTruncated;
        outInfo.statusDetail = "File smaller than 192-byte minimum PS3 PKG header.";
        return Result::fail(ErrorCode::PkgTruncated);
    }

    // Check magic "\x7FPKG"
    if (data[0] != 0x7Fu || data[1] != 'P' || data[2] != 'K' || data[3] != 'G') {
        outInfo.validationStatus = PkgValidationStatus::InvalidHeader;
        outInfo.errorCode = ErrorCode::PkgInvalidHeader;
        outInfo.statusDetail = "Invalid PKG magic (expected 0x7F 'P' 'K' 'G').";
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::PkgInvalidHeader, "pkg",
                      "Rejected file without 0x7FPKG magic header.");
        }
        return Result::fail(ErrorCode::PkgInvalidHeader);
    }

    const u16 revRaw = readBe16(data + 0x04);
    const u16 typeRaw = readBe16(data + 0x06);
    const u32 metaOffset = readBe32(data + 0x08);
    const u32 metaCount = readBe32(data + 0x0C);
    const u32 headerSize = readBe32(data + 0x10);
    const u32 itemCount = readBe32(data + 0x14);
    const u64 totalSize = readBe64(data + 0x18);
    const u64 dataOffset = readBe64(data + 0x20);
    const u64 dataSize = readBe64(data + 0x28);

    outInfo.revision = (revRaw == 0x8000u) ? PkgRevision::Retail
                     : (revRaw == 0x0000u) ? PkgRevision::Debug
                                           : PkgRevision::Unknown;
    outInfo.pkgType = typeRaw;
    outInfo.headerSize = headerSize;
    outInfo.itemCount = itemCount;
    outInfo.declaredTotalSize = totalSize;
    outInfo.dataOffset = dataOffset;
    outInfo.dataSize = dataSize;

    // Extract Content ID strictly from header bytes 0x30..0x53 (max 36 chars)
    std::string cid;
    for (std::size_t i = 0; i < 36; ++i) {
        const char ch = static_cast<char>(data[0x30 + i]);
        if (ch == '\0') break;
        if (!isPrintableAscii(ch)) {
            cid.clear();
            break;
        }
        cid.push_back(ch);
    }
    outInfo.contentId = cid;
    if (extractTitleIdFromContentId(cid, outInfo.titleId)) {
        outInfo.metadataProvenance = PkgMetadataProvenance::HeaderContentId;
    }

    if (totalSize < kMinPkgFileBytes ||
        headerSize < 0x80u ||
        dataOffset < 0x80u ||
        dataOffset > totalSize ||
        dataSize > totalSize - dataOffset) {
        outInfo.validationStatus = PkgValidationStatus::InvalidHeader;
        outInfo.errorCode = ErrorCode::PkgInvalidHeader;
        outInfo.statusDetail = "PKG header offsets or data range are malformed.";
        return Result::fail(ErrorCode::PkgInvalidHeader);
    }

    if (actualFileSize < totalSize) {
        outInfo.validationStatus = PkgValidationStatus::Truncated;
        outInfo.errorCode = ErrorCode::PkgTruncated;
        outInfo.statusDetail = "PKG file is truncated compared to header totalSize.";
        return Result::fail(ErrorCode::PkgTruncated);
    }

    if (actualFileSize > totalSize) {
        outInfo.validationStatus = PkgValidationStatus::SizeMismatch;
        outInfo.errorCode = ErrorCode::PkgInvalidHeader;
        outInfo.statusDetail = "File size exceeds declared PKG header totalSize.";
        return Result::fail(ErrorCode::PkgInvalidHeader);
    }

    // Parse optional metadata records inside [metaOffset, dataOffset)
    if (metaCount > 0) {
        if (metaCount > kMaxMetadataEntries ||
            metaOffset < 0x80u ||
            static_cast<u64>(metaOffset) >= dataOffset ||
            static_cast<u64>(metaOffset) > bufSize) {
            outInfo.validationStatus = PkgValidationStatus::CorruptMetadata;
            outInfo.errorCode = ErrorCode::ParseError;
            outInfo.statusDetail = "PKG metadata table offset or count is out of bounds.";
            return Result::fail(ErrorCode::ParseError);
        }

        std::size_t pos = static_cast<std::size_t>(metaOffset);
        const std::size_t metaLimit =
            (dataOffset < static_cast<u64>(bufSize))
                ? static_cast<std::size_t>(dataOffset)
                : bufSize;

        for (u32 i = 0; i < metaCount; ++i) {
            if (pos + 8u > metaLimit) {
                outInfo.validationStatus = PkgValidationStatus::CorruptMetadata;
                outInfo.errorCode = ErrorCode::ParseError;
                outInfo.statusDetail = "Truncated PKG metadata entry.";
                return Result::fail(ErrorCode::ParseError);
            }
            const u32 metaId = readBe32(data + pos);
            const u32 metaLen = readBe32(data + pos + 4u);
            pos += 8u;
            if (metaLen > metaLimit - pos) {
                outInfo.validationStatus = PkgValidationStatus::CorruptMetadata;
                outInfo.errorCode = ErrorCode::ParseError;
                outInfo.statusDetail = "PKG metadata entry length overflows bounds.";
                return Result::fail(ErrorCode::ParseError);
            }

            if (metaId == 0x01u && metaLen == 4u) {
                outInfo.drmType = readBe32(data + pos);
            } else if (metaId == 0x02u && metaLen == 4u) {
                outInfo.rawContentType = readBe32(data + pos);
                outInfo.metadataProvenance = PkgMetadataProvenance::HeaderMetadataTable;
            } else if (metaId == 0x04u && metaLen == 4u && outInfo.packageVersion.empty()) {
                char verBuf[16];
                std::snprintf(verBuf, sizeof(verBuf), "%02X.%02X",
                              data[pos], data[pos + 1]);
                outInfo.packageVersion = verBuf;
            } else if (metaId == 0x0Eu && metaLen > 0 && metaLen <= 16u) {
                std::string ver;
                for (u32 j = 0; j < metaLen; ++j) {
                    const char ch = static_cast<char>(data[pos + j]);
                    if (ch == '\0') break;
                    if (isPrintableAscii(ch)) ver.push_back(ch);
                }
                if (!ver.empty()) outInfo.packageVersion = ver;
            }
            pos += metaLen;
        }
    }

    outInfo.contentKind = mapContentType(outInfo.pkgType, outInfo.rawContentType);
    if (outInfo.contentKind == PkgContentKind::UnsupportedType) {
        outInfo.validationStatus = PkgValidationStatus::InvalidHeader;
        outInfo.errorCode = ErrorCode::UnsupportedEnvironment;
        outInfo.statusDetail = "Unsupported PKG platform type (non-PS3 package).";
        return Result::fail(ErrorCode::UnsupportedEnvironment);
    }

    outInfo.validationStatus = PkgValidationStatus::ValidStructure;
    outInfo.errorCode = ErrorCode::Ok;
    outInfo.statusDetail = "Structural header valid (cryptographic signature NOT verified).";
    return Result::success();
}

Result PkgParser::inspectFile(const char* path,
                              const std::string& sourceLabel,
                              bool computeSha256,
                              const std::string& expectedSha256Hex,
                              PkgInfo& outInfo,
                              ErrorLog* log) noexcept {
    outInfo = PkgInfo{};
    outInfo.filePath = path ? path : "";
    outInfo.fileName = extractBaseName(path);
    outInfo.sourceLabel = sourceLabel;

    if (!path || path[0] == '\0' || !CompatibilityLayer::isPathSafeForRead(path)) {
        outInfo.validationStatus = PkgValidationStatus::MissingOrInaccessible;
        outInfo.errorCode = ErrorCode::SecurityPathBlocked;
        outInfo.statusDetail = "Blocked unsafe or empty PKG file path.";
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }

    struct stat st {};
    if (::stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0) {
        outInfo.validationStatus = PkgValidationStatus::MissingOrInaccessible;
        outInfo.errorCode = ErrorCode::SourceUnavailable;
        outInfo.statusDetail = "PKG file missing or source storage disconnected.";
        return Result::fail(ErrorCode::SourceUnavailable);
    }

    const u64 actualSize = static_cast<u64>(st.st_size);
    std::FILE* fp = std::fopen(path, "rb");
    if (!fp) {
        outInfo.validationStatus = PkgValidationStatus::MissingOrInaccessible;
        outInfo.errorCode = ErrorCode::IoOpenFailed;
        outInfo.statusDetail = "Unable to open PKG file for inspection.";
        return Result::fail(ErrorCode::IoOpenFailed);
    }

    const std::size_t readLen = (actualSize < kMaxHeaderReadBytes)
                                    ? static_cast<std::size_t>(actualSize)
                                    : kMaxHeaderReadBytes;
    std::vector<u8> hdrBuf(readLen);
    if (readLen > 0) {
        const std::size_t got = std::fread(hdrBuf.data(), 1, readLen, fp);
        if (got != readLen) {
            std::fclose(fp);
            outInfo.validationStatus = PkgValidationStatus::MissingOrInaccessible;
            outInfo.errorCode = ErrorCode::IoReadFailed;
            outInfo.statusDetail = "Failed to read PKG header bytes.";
            return Result::fail(ErrorCode::IoReadFailed);
        }
    }
    std::fclose(fp);

    const Result parseRes = parseHeaderMemory(hdrBuf.data(), hdrBuf.size(), actualSize, outInfo, log);
    if (!parseRes.ok()) {
        return parseRes;
    }

    if (computeSha256 || !expectedSha256Hex.empty()) {
        std::string actualHex;
        if (!Sha256::digestFileHex(path, actualHex)) {
            outInfo.validationStatus = PkgValidationStatus::MissingOrInaccessible;
            outInfo.errorCode = ErrorCode::IoReadFailed;
            outInfo.statusDetail = "Streaming SHA-256 read failed.";
            return Result::fail(ErrorCode::IoReadFailed);
        }
        outInfo.sha256Hex = actualHex;
        outInfo.sha256Computed = true;

        if (!expectedSha256Hex.empty()) {
            outInfo.hasExpectedSha256 = true;
            outInfo.expectedSha256Matched = Sha256::equalsHexIgnoreCase(actualHex, expectedSha256Hex);
            if (!outInfo.expectedSha256Matched) {
                outInfo.validationStatus = PkgValidationStatus::ChecksumMismatch;
                outInfo.errorCode = ErrorCode::ChecksumMismatch;
                outInfo.statusDetail = "SHA-256 checksum does not match trusted expected digest.";
                if (log) {
                    log->push(ErrorSeverity::Error, ErrorCode::ChecksumMismatch, "pkg",
                              "PKG SHA-256 mismatch against expected checksum.");
                }
                return Result::fail(ErrorCode::ChecksumMismatch);
            }
            outInfo.statusDetail = "Structural header and expected SHA-256 matched (signature unverified).";
        }
    }

    return Result::success();
}

} // namespace nexus
