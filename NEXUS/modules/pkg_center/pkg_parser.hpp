#pragma once

#include "../../source/core/nexus_types.hpp"

#include <cstddef>
#include <string>

namespace nexus {

class ErrorLog;

enum class PkgRevision : u8 {
    Unknown = 0,
    Debug = 1,
    Retail = 2
};

enum class PkgContentKind : u8 {
    Unknown = 0,
    Ps3GameOrHomebrew = 1,
    GameData = 2,
    Theme = 3,
    UpdateOrPatch = 4,
    PspOrMinis = 5,
    UnsupportedType = 6
};

enum class PkgValidationStatus : u8 {
    ValidStructure = 0,
    MissingOrInaccessible = 1,
    TooSmall = 2,
    InvalidHeader = 3,
    Truncated = 4,
    SizeMismatch = 5,
    TooLarge = 6,
    CorruptMetadata = 7,
    ChecksumMismatch = 8
};

enum class PkgSignatureStatus : u8 {
    UnverifiedStructureOnly = 0
};

enum class PkgMetadataProvenance : u8 {
    None = 0,
    HeaderContentId = 1,
    HeaderMetadataTable = 2
};

struct PkgInfo {
    std::string filePath;
    std::string fileName;
    std::string sourceLabel;
    u64 fileSizeBytes{0};

    // Parsed from big-endian \x7FPKG header (never inferred from filename)
    PkgRevision revision{PkgRevision::Unknown};
    u16 pkgType{0};
    u32 headerSize{0};
    u32 itemCount{0};
    u64 declaredTotalSize{0};
    u64 dataOffset{0};
    u64 dataSize{0};
    u32 drmType{0};
    u32 rawContentType{0};
    PkgContentKind contentKind{PkgContentKind::Unknown};
    std::string contentId;
    std::string titleId; // Extracted ONLY from valid header Content ID
    std::string packageVersion;
    PkgMetadataProvenance metadataProvenance{PkgMetadataProvenance::None};

    // Validation & Hashing
    PkgValidationStatus validationStatus{PkgValidationStatus::MissingOrInaccessible};
    PkgSignatureStatus signatureStatus{PkgSignatureStatus::UnverifiedStructureOnly};
    ErrorCode errorCode{ErrorCode::Ok};
    std::string sha256Hex;
    bool sha256Computed{false};
    bool hasExpectedSha256{false};
    bool expectedSha256Matched{false};
    std::string statusDetail;

    bool isStructurallyValid() const noexcept {
        return validationStatus == PkgValidationStatus::ValidStructure;
    }
};

// Bounded streaming Sony PS3 PKG header parser and structural validator.
// Reads at most 64 KiB for header + metadata table, and hashes payload via 4 KiB chunks.
class PkgParser {
public:
    static constexpr std::size_t kMinPkgFileBytes = 192u;
    static constexpr std::size_t kMaxHeaderReadBytes = 64u * 1024u;
    static constexpr u32 kMaxMetadataEntries = 64u;
    // Standard FAT32 single-file ceiling (4 GiB - 1 byte) for USB compatibility checks
    static constexpr u64 kFat32MaxFileBytes = 0xFFFFFFFFull;
    // Configurable safety ceiling for internal PKG handling (16 GiB)
    static constexpr u64 kMaxSupportedPkgBytes = 16ull * 1024ull * 1024ull * 1024ull;

    static Result parseHeaderMemory(const u8* data,
                                    std::size_t bufSize,
                                    u64 actualFileSize,
                                    PkgInfo& outInfo,
                                    ErrorLog* log = nullptr) noexcept;

    static Result inspectFile(const char* path,
                              const std::string& sourceLabel,
                              bool computeSha256,
                              const std::string& expectedSha256Hex,
                              PkgInfo& outInfo,
                              ErrorLog* log = nullptr) noexcept;

    static bool extractTitleIdFromContentId(const std::string& contentId, std::string& outTitleId);
    static const char* validationLocKey(PkgValidationStatus status) noexcept;
    static const char* contentKindLocKey(PkgContentKind kind) noexcept;
    static const char* revisionLabel(PkgRevision rev) noexcept;
};

} // namespace nexus
