#include "pkg_center_module.hpp"
#include "../../source/core/nexus_error.hpp"
#include "../game_library/game_library.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <ppu-lv2.h>
#include <sys/file.h>
#else
#include <sys/statvfs.h>
#endif

namespace nexus {

namespace {

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
s32 ps3FsGetFreeSize(const char* path, u32* blockSize, u64* freeBlocks) noexcept {
    lv2syscall3(840,
                reinterpret_cast<u64>(path),
                reinterpret_cast<u64>(blockSize),
                reinterpret_cast<u64>(freeBlocks));
    return_to_user_prog(s32);
}
#endif

bool hasPkgExtension(const char* name) noexcept {
    if (!name) return false;
    const std::size_t len = std::strlen(name);
    if (len < 4) return false;
    const char* ext = name + (len - 4);
    return ext[0] == '.' &&
           (ext[1] == 'p' || ext[1] == 'P') &&
           (ext[2] == 'k' || ext[2] == 'K') &&
           (ext[3] == 'g' || ext[3] == 'G');
}

std::string toLowerCopy(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

bool containsIgnoreCase(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    return toLowerCopy(hay).find(toLowerCopy(needle)) != std::string::npos;
}

bool ensureDirExists(const char* path) noexcept {
    if (!path || path[0] == '\0') return false;
    struct stat st {};
    if (::stat(path, &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
#if defined(_WIN32)
    return false;
#else
    return ::mkdir(path, 0775) == 0;
#endif
}

bool isUsbSourceLabel(const std::string& label) noexcept {
    return label.size() >= 3 &&
           (label[0] == 'U' || label[0] == 'u') &&
           (label[1] == 'S' || label[1] == 's') &&
           (label[2] == 'B' || label[2] == 'b');
}

bool isHddSourceLabel(const std::string& label) noexcept {
    return !isUsbSourceLabel(label);
}

std::string stripTabsAndNewlines(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        if (c == '\t' || c == '\r' || c == '\n') {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

bool parseU64Strict(const std::string& s, u64& outVal) noexcept {
    if (s.empty()) return false;
    u64 v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        const u64 d = static_cast<u64>(c - '0');
        if (v > (0xFFFFFFFFFFFFFFFFull - d) / 10ull) return false;
        v = v * 10ull + d;
    }
    outVal = v;
    return true;
}

} // namespace

u8 PkgOperationStatus::progressPercent() const noexcept {
    if (phase == PkgInstallPhase::Completed) return 100;
    if (totalBytes == 0) return 0;
    if (bytesProcessed >= totalBytes) return 100;
    const u64 pct = (bytesProcessed * 100ull) / totalBytes;
    return static_cast<u8>(pct > 100ull ? 100ull : pct);
}

Result Ps3UserlandPkgBackend::beginInstall(const PkgInfo& pkg, ErrorLog* log) noexcept {
    (void)pkg;
    if (log) {
        log->push(ErrorSeverity::Warning, ErrorCode::NotImplemented, "pkg_center",
                  "Direct in-app silent PKG install is unavailable in PSL1GHT userland; use XMB staging.");
    }
    return Result::fail(ErrorCode::NotImplemented);
}

Result Ps3UserlandPkgBackend::stepInstall(u8& outPercent, bool& outFinished,
                                          std::string& outDetail, ErrorLog* log) noexcept {
    (void)log;
    outPercent = 0;
    outFinished = true;
    outDetail = "Direct install API unavailable in PS3 userland; stage to /dev_hdd0/packages instead.";
    return Result::fail(ErrorCode::NotImplemented);
}

void Ps3UserlandPkgBackend::cancelInstall(ErrorLog* log) noexcept {
    (void)log;
}

bool SystemStorageSpaceProbe::queryFreeBytes(const char* path, u64& outFreeBytes) const noexcept {
    outFreeBytes = 0;
    if (!path || path[0] == '\0') return false;

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    u32 blockSize = 0;
    u64 freeBlocks = 0;
    const char* probePath = (std::strncmp(path, "/dev_hdd0", 9) == 0) ? "/dev_hdd0" : path;
    if (ps3FsGetFreeSize(probePath, &blockSize, &freeBlocks) == 0) {
        outFreeBytes = static_cast<u64>(blockSize) * freeBlocks;
        return true;
    }
    return false;
#else
    struct statvfs sv {};
    if (::statvfs(path, &sv) == 0 && sv.f_frsize > 0) {
        outFreeBytes = static_cast<u64>(sv.f_bavail) * static_cast<u64>(sv.f_frsize);
        return true;
    }
    // Fallback to "." when subdirectory hasn't been created yet on host
    if (::statvfs(".", &sv) == 0 && sv.f_frsize > 0) {
        outFreeBytes = static_cast<u64>(sv.f_bavail) * static_cast<u64>(sv.f_frsize);
        return true;
    }
    return false;
#endif
}

PkgCenterModule::~PkgCenterModule() noexcept {
    closeStageHandles(true);
}

void PkgCenterModule::configure(const StorageEngine& storage,
                                IPkgInstallerBackend* customBackend,
                                IStorageSpaceProbe* customSpaceProbe) noexcept {
    m_backend = customBackend ? customBackend : &m_defaultBackend;
    m_spaceProbe = customSpaceProbe ? customSpaceProbe : &m_defaultSpaceProbe;
    resetDefaultPs3ScanRoots(storage);

#if defined(NEXUS_HOST_BUILD)
    m_stagingDir = storage.resolveAppPath("downloads");
#else
    m_stagingDir = "/dev_hdd0/packages";
#endif

    const std::string histPath = storage.resolveAppPath(m_historyRelPath.c_str());
    if (storage.fileExists(histPath.c_str())) {
        loadHistory(storage, histPath.c_str(), nullptr);
    }
}

void PkgCenterModule::setScanRoots(const std::vector<std::pair<std::string, std::string>>& rootsWithLabels) {
    m_scanRoots = rootsWithLabels;
}

void PkgCenterModule::resetDefaultPs3ScanRoots(const StorageEngine& storage) {
    m_scanRoots.clear();
#if defined(NEXUS_HOST_BUILD)
    m_scanRoots.push_back({storage.resolveAppPath("downloads"), "Downloads"});
    m_scanRoots.push_back({storage.resolveAppPath("packages"), "HDD0/packages"});
#else
    m_scanRoots.push_back({"/dev_hdd0/packages", "HDD0/packages"});
    m_scanRoots.push_back({storage.resolveAppPath("downloads"), "Downloads"});
    for (int i = 0; i < 8; ++i) {
        char rootBuf[32];
        char pkgSubBuf[48];
        char labelBuf[16];
        std::snprintf(rootBuf, sizeof(rootBuf), "/dev_usb00%d", i);
        std::snprintf(pkgSubBuf, sizeof(pkgSubBuf), "/dev_usb00%d/packages", i);
        std::snprintf(labelBuf, sizeof(labelBuf), "USB00%d", i);
        m_scanRoots.push_back({std::string(rootBuf), std::string(labelBuf)});
        m_scanRoots.push_back({std::string(pkgSubBuf), std::string(labelBuf)});
    }
#endif
}

void PkgCenterModule::setStagingDirectory(const std::string& dirPath) {
    if (!dirPath.empty()) {
        m_stagingDir = dirPath;
    }
}

void PkgCenterModule::beginScan(ErrorLog* log) {
    m_pendingScan.clear();
    m_packages.clear();
    m_scanProcessed = 0;
    m_scanTotal = 0;
    m_scanning = false;

    std::vector<std::string> seenPaths;
    for (const auto& root : m_scanRoots) {
        if (!CompatibilityLayer::isPathSafeForRead(root.first.c_str())) {
            continue;
        }
        DIR* dir = ::opendir(root.first.c_str());
        if (!dir) {
            continue;
        }
        struct dirent* ent = nullptr;
        while ((ent = ::readdir(dir)) != nullptr) {
            if (ent->d_name[0] == '.') continue;
            if (!hasPkgExtension(ent->d_name)) continue;

            std::string fullPath = root.first;
            if (!fullPath.empty() && fullPath.back() != '/') {
                fullPath.push_back('/');
            }
            fullPath += ent->d_name;

            if (std::find(seenPaths.begin(), seenPaths.end(), fullPath) != seenPaths.end()) {
                continue;
            }
            seenPaths.push_back(fullPath);

            if (m_pendingScan.size() < kMaxPackages) {
                m_pendingScan.push_back(ScanCandidate{fullPath, root.second});
            }
        }
        ::closedir(dir);
    }

    m_scanTotal = m_pendingScan.size();
    m_scanning = !m_pendingScan.empty();

    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "pkg_center",
                  "PKG scan queued across configured USB/HDD0 roots.");
    }
}

bool PkgCenterModule::stepScan(std::size_t maxPerFrame, ErrorLog* log) {
    if (!m_scanning) return false;
    if (maxPerFrame == 0) maxPerFrame = 1;

    std::size_t done = 0;
    while (m_scanProcessed < m_pendingScan.size() && done < maxPerFrame) {
        const ScanCandidate& cand = m_pendingScan[m_scanProcessed++];
        PkgInfo info;
        PkgParser::inspectFile(cand.filePath.c_str(), cand.sourceLabel, false, "", info, log);
        if (m_packages.size() < kMaxPackages) {
            m_packages.push_back(info);
        }
        ++done;
    }

    if (m_scanProcessed >= m_pendingScan.size()) {
        m_scanning = false;
        m_pendingScan.clear();
        return false;
    }
    return true;
}

void PkgCenterModule::refreshPackages(ErrorLog* log) {
    beginScan(log);
    while (stepScan(32, log)) {
    }
}

std::vector<std::size_t> PkgCenterModule::queryIndices(PkgFilterMode filter,
                                                       PkgSortMode sortMode,
                                                       const std::string& searchQuery) const {
    std::vector<std::size_t> indices;
    indices.reserve(m_packages.size());

    for (std::size_t i = 0; i < m_packages.size(); ++i) {
        const PkgInfo& p = m_packages[i];
        if (filter == PkgFilterMode::UsbOnly && !isUsbSourceLabel(p.sourceLabel)) continue;
        if (filter == PkgFilterMode::HddOnly && !isHddSourceLabel(p.sourceLabel)) continue;
        if (filter == PkgFilterMode::ValidOnly && !p.isStructurallyValid()) continue;
        if (filter == PkgFilterMode::IssuesOnly && p.isStructurallyValid()) continue;

        if (!searchQuery.empty()) {
            const bool matched = containsIgnoreCase(p.fileName, searchQuery) ||
                                 containsIgnoreCase(p.contentId, searchQuery) ||
                                 containsIgnoreCase(p.titleId, searchQuery) ||
                                 containsIgnoreCase(p.sourceLabel, searchQuery);
            if (!matched) continue;
        }
        indices.push_back(i);
    }

    std::sort(indices.begin(), indices.end(), [&](std::size_t a, std::size_t b) {
        const PkgInfo& pa = m_packages[a];
        const PkgInfo& pb = m_packages[b];
        if (sortMode == PkgSortMode::SizeDesc) {
            if (pa.fileSizeBytes != pb.fileSizeBytes) return pa.fileSizeBytes > pb.fileSizeBytes;
        } else if (sortMode == PkgSortMode::Source) {
            const int cmp = toLowerCopy(pa.sourceLabel).compare(toLowerCopy(pb.sourceLabel));
            if (cmp != 0) return cmp < 0;
        }
        return toLowerCopy(pa.fileName) < toLowerCopy(pb.fileName);
    });

    return indices;
}

Result PkgCenterModule::inspectPackage(std::size_t rawIndex,
                                       bool computeSha256,
                                       const std::string& expectedSha256Hex,
                                       ErrorLog* log) noexcept {
    if (rawIndex >= m_packages.size()) {
        return Result::fail(ErrorCode::InvalidArgument);
    }
    PkgInfo updated;
    const Result r = PkgParser::inspectFile(
        m_packages[rawIndex].filePath.c_str(),
        m_packages[rawIndex].sourceLabel,
        computeSha256,
        expectedSha256Hex,
        updated,
        log);
    m_packages[rawIndex] = updated;
    return r;
}

PkgEnvironmentAssessment PkgCenterModule::validateForEnvironment(const PkgInfo& pkg,
                                                                 const CompatibilityLayer& compat) {
    PkgEnvironmentAssessment res;
    const FeatureCapabilityEntry& stageFeat = compat.featureStatus(NexusFeatureId::PkgXmbHddStaging);
    const FeatureCapabilityEntry& directFeat = compat.featureStatus(NexusFeatureId::PkgDirectInstall);
    res.stagingAvailability = stageFeat.availability;
    res.directInstallAvailability = directFeat.availability;
    res.fat32SizeWarning = (pkg.fileSizeBytes > PkgParser::kFat32MaxFileBytes);

    if (!pkg.isStructurallyValid()) {
        res.compatible = false;
        res.summary = pkg.statusDetail;
        res.guidance = "Re-copy or re-download package before staging or installing.";
        return res;
    }

    const RuntimeEnvironment env = compat.capabilities().environment;
    if (env == RuntimeEnvironment::Hen) {
        res.compatible = true;
        res.summary = "PS3HEN: Stage to /dev_hdd0/packages, then enable HEN & install via XMB Package Manager.";
        res.guidance = "Do not use direct flash/LV2 tricks; signed NPDRM-free homebrew PKGs work after HEN enable.";
    } else if (env == RuntimeEnvironment::CfwCobra || env == RuntimeEnvironment::CfwStandard) {
        res.compatible = true;
        res.summary = "CFW: Stage to /dev_hdd0/packages or install directly from XMB Package Manager.";
        res.guidance = "Debug and retail NPDRM-free PKGs are supported by CFW Package Manager.";
    } else if (env == RuntimeEnvironment::HostSimulation) {
        res.compatible = true;
        res.summary = "Host Simulation: Structural PKG check & staging simulation active (Non-PS3).";
        res.guidance = "Real PS3 installation occurs on CFW/HEN console via XMB Package Manager.";
    } else {
        res.compatible = false;
        res.summary = "Environment Unknown/Unavailable: Read-only structural validation only.";
        res.guidance = "Verify CFW or enabled PS3HEN on hardware before installing packages.";
    }

    if (res.fat32SizeWarning) {
        res.guidance += " Warning: >4 GiB PKG exceeds FAT32 single-file USB limit.";
    }
    return res;
}

std::string PkgCenterModule::sanitizePkgFileName(const std::string& name) {
    std::string out;
    for (char c : name) {
        const bool ok = (c >= 'A' && c <= 'Z') ||
                        (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') ||
                        c == '.' || c == '_' || c == '-';
        if (ok) {
            out.push_back(c);
        } else if (c == ' ') {
            out.push_back('_');
        }
    }
    while (!out.empty() && out.front() == '.') {
        out.erase(out.begin());
    }
    if (out.empty()) {
        out = "package.pkg";
    }
    if (!hasPkgExtension(out.c_str())) {
        out += ".pkg";
    }
    return out;
}

Result PkgCenterModule::requestOperation(std::size_t rawIndex,
                                         PkgOperationMode mode,
                                         const std::string& expectedSha256Hex,
                                         const CompatibilityLayer& compat,
                                         u64 nowEpochSeconds,
                                         ErrorLog* log) noexcept {
    if (m_op.isBusy()) {
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::PkgDuplicateRequest, "pkg_center",
                      "Ignored duplicate PKG operation request while confirmation/operation active.");
        }
        return Result::fail(ErrorCode::PkgDuplicateRequest);
    }

    if (rawIndex >= m_packages.size()) {
        return Result::fail(ErrorCode::InvalidArgument);
    }

    // Re-inspect source file right before staging/install to catch unplugged USB or truncation
    PkgInfo liveInfo;
    const Result inspectRes = PkgParser::inspectFile(
        m_packages[rawIndex].filePath.c_str(),
        m_packages[rawIndex].sourceLabel,
        false,
        "",
        liveInfo,
        log);
    m_packages[rawIndex] = liveInfo;

    if (!inspectRes.ok()) {
        m_op = PkgOperationStatus{};
        m_op.phase = PkgInstallPhase::Failed;
        m_op.mode = mode;
        m_op.fileName = liveInfo.fileName;
        m_op.sourcePath = liveInfo.filePath;
        m_op.sourceLabel = liveInfo.sourceLabel;
        m_op.lastError = inspectRes.code;
        m_op.statusMessage = liveInfo.statusDetail;
        return inspectRes;
    }

    if (mode == PkgOperationMode::DirectInstall && (!m_backend || !m_backend->supportsDirectInstall())) {
        m_op = PkgOperationStatus{};
        m_op.phase = PkgInstallPhase::Failed;
        m_op.mode = mode;
        m_op.fileName = liveInfo.fileName;
        m_op.titleId = liveInfo.titleId;
        m_op.contentId = liveInfo.contentId;
        m_op.sourcePath = liveInfo.filePath;
        m_op.sourceLabel = liveInfo.sourceLabel;
        m_op.lastError = ErrorCode::NotImplemented;
        m_op.statusMessage =
            "Direct silent PKG install is unsupported in PSL1GHT userland. Use Stage to XMB Package Manager.";
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::NotImplemented, "pkg_center",
                      m_op.statusMessage.c_str());
        }
        return Result::fail(ErrorCode::NotImplemented);
    }

    std::string destPath;
    if (mode == PkgOperationMode::StageToHddPackages) {
        if (!CompatibilityLayer::isPathSafeForWrite(m_stagingDir.c_str(), false)) {
            return Result::fail(ErrorCode::SecurityPathBlocked);
        }
        destPath = m_stagingDir;
        if (!destPath.empty() && destPath.back() != '/') {
            destPath.push_back('/');
        }
        destPath += sanitizePkgFileName(liveInfo.fileName);
        if (!CompatibilityLayer::isPathSafeForWrite(destPath.c_str(), false)) {
            return Result::fail(ErrorCode::SecurityPathBlocked);
        }

        // Check destination free space when copying from USB/other path
        if (destPath != liveInfo.filePath && m_spaceProbe) {
            u64 freeBytes = 0;
            const u64 requiredBytes = liveInfo.fileSizeBytes + kSafetyMarginBytes;
            if (m_spaceProbe->queryFreeBytes(m_stagingDir.c_str(), freeBytes) &&
                freeBytes < requiredBytes) {
                m_op = PkgOperationStatus{};
                m_op.phase = PkgInstallPhase::Failed;
                m_op.mode = mode;
                m_op.fileName = liveInfo.fileName;
                m_op.sourcePath = liveInfo.filePath;
                m_op.destinationPath = destPath;
                m_op.lastError = ErrorCode::InsufficientStorage;
                m_op.statusMessage = "Insufficient HDD0 storage for staging PKG (+1 MiB margin).";
                if (log) {
                    log->push(ErrorSeverity::Error, ErrorCode::InsufficientStorage, "pkg_center",
                              m_op.statusMessage.c_str());
                }
                return Result::fail(ErrorCode::InsufficientStorage);
            }
        }
    } else {
        destPath = "/dev_hdd0/game/" + (liveInfo.titleId.empty() ? std::string("PKG") : liveInfo.titleId);
    }

    const PkgEnvironmentAssessment envCheck = validateForEnvironment(liveInfo, compat);
    if (!envCheck.compatible && mode == PkgOperationMode::StageToHddPackages &&
        compat.capabilities().environment == RuntimeEnvironment::DetectionUnavailable) {
        // Still allow staging if HDD0 is writable on host/device; only warn in message
    }

    m_op = PkgOperationStatus{};
    m_op.phase = PkgInstallPhase::Confirming;
    m_op.mode = mode;
    m_op.fileName = liveInfo.fileName;
    m_op.titleId = liveInfo.titleId;
    m_op.contentId = liveInfo.contentId;
    m_op.sourcePath = liveInfo.filePath;
    m_op.sourceLabel = liveInfo.sourceLabel;
    m_op.destinationPath = destPath;
    m_op.expectedSha256 = expectedSha256Hex;
    m_op.totalBytes = liveInfo.fileSizeBytes;
    m_op.bytesProcessed = 0;
    m_op.lastError = ErrorCode::Ok;
    m_op.statusMessage = envCheck.summary;
    m_pendingTimestamp = nowEpochSeconds;
    return Result::success();
}

Result PkgCenterModule::confirmAndStart(const StorageEngine& storage, ErrorLog* log) noexcept {
    if (m_op.phase != PkgInstallPhase::Confirming) {
        return Result::fail(ErrorCode::InvalidArgument);
    }

    m_op.phase = PkgInstallPhase::Validating;

    PkgInfo liveInfo;
    const Result inspectRes = PkgParser::inspectFile(
        m_op.sourcePath.c_str(), m_op.sourceLabel, false, "", liveInfo, log);
    if (!inspectRes.ok()) {
        m_op.phase = PkgInstallPhase::Failed;
        m_op.lastError = inspectRes.code;
        m_op.statusMessage = liveInfo.statusDetail;
        recordHistory(storage, PkgInstallPhase::Failed, inspectRes.code, m_op.statusMessage, log);
        return inspectRes;
    }

    if (m_op.mode == PkgOperationMode::DirectInstall) {
        if (!m_backend || !m_backend->supportsDirectInstall()) {
            m_op.phase = PkgInstallPhase::Failed;
            m_op.lastError = ErrorCode::NotImplemented;
            m_op.statusMessage = "Direct PKG install backend unavailable.";
            recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::NotImplemented, m_op.statusMessage, log);
            return Result::fail(ErrorCode::NotImplemented);
        }
        const Result bRes = m_backend->beginInstall(liveInfo, log);
        if (!bRes.ok()) {
            m_op.phase = PkgInstallPhase::Failed;
            m_op.lastError = bRes.code;
            m_op.statusMessage = "Direct install backend rejected package.";
            recordHistory(storage, PkgInstallPhase::Failed, bRes.code, m_op.statusMessage, log);
            return bRes;
        }
        m_op.phase = PkgInstallPhase::Transferring;
        m_op.statusMessage = "Installing via configured backend...";
        return Result::success();
    }

    // Mode: StageToHddPackages
    if (m_op.sourcePath == m_op.destinationPath) {
        m_op.phase = PkgInstallPhase::Verifying;
        std::string actualSha;
        if (!Sha256::digestFileHex(m_op.sourcePath.c_str(), actualSha)) {
            m_op.phase = PkgInstallPhase::Failed;
            m_op.lastError = ErrorCode::IoReadFailed;
            m_op.statusMessage = "SHA-256 verification failed on staged PKG.";
            recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::IoReadFailed, m_op.statusMessage, log);
            return Result::fail(ErrorCode::IoReadFailed);
        }
        m_op.computedSha256 = actualSha;
        if (!m_op.expectedSha256.empty() && !Sha256::equalsHexIgnoreCase(actualSha, m_op.expectedSha256)) {
            m_op.phase = PkgInstallPhase::Failed;
            m_op.lastError = ErrorCode::ChecksumMismatch;
            m_op.statusMessage = "Expected SHA-256 mismatch on staged PKG.";
            recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::ChecksumMismatch, m_op.statusMessage, log);
            return Result::fail(ErrorCode::ChecksumMismatch);
        }
        m_op.bytesProcessed = m_op.totalBytes;
        m_op.phase = PkgInstallPhase::Completed;
        m_op.lastError = ErrorCode::Ok;
        m_op.statusMessage = "PKG verified in staging directory; install via XMB Package Manager.";
        recordHistory(storage, PkgInstallPhase::Completed, ErrorCode::Ok, m_op.statusMessage, log);
        return Result::success();
    }

    ensureDirExists(m_stagingDir.c_str());
    if (!CompatibilityLayer::isPathSafeForWrite(m_op.destinationPath.c_str(), false)) {
        m_op.phase = PkgInstallPhase::Failed;
        m_op.lastError = ErrorCode::SecurityPathBlocked;
        m_op.statusMessage = "Blocked unsafe staging path.";
        recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::SecurityPathBlocked, m_op.statusMessage, log);
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }

    m_partPath = m_op.destinationPath + ".part";
    m_srcFp = std::fopen(m_op.sourcePath.c_str(), "rb");
    if (!m_srcFp) {
        m_op.phase = PkgInstallPhase::Failed;
        m_op.lastError = ErrorCode::SourceUnavailable;
        m_op.statusMessage = "Source PKG disappeared before transfer started.";
        recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::SourceUnavailable, m_op.statusMessage, log);
        return Result::fail(ErrorCode::SourceUnavailable);
    }

    m_dstFp = std::fopen(m_partPath.c_str(), "wb");
    if (!m_dstFp) {
        closeStageHandles(false);
        m_op.phase = PkgInstallPhase::Failed;
        m_op.lastError = ErrorCode::IoOpenFailed;
        m_op.statusMessage = "Failed to open HDD0 .part staging file.";
        recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::IoOpenFailed, m_op.statusMessage, log);
        return Result::fail(ErrorCode::IoOpenFailed);
    }

    m_op.phase = PkgInstallPhase::Transferring;
    m_op.bytesProcessed = 0;
    m_op.totalBytes = liveInfo.fileSizeBytes;
    m_op.statusMessage = "Staging PKG to /dev_hdd0/packages (.part)...";
    return Result::success();
}

bool PkgCenterModule::stepOperation(const StorageEngine& storage, ErrorLog* log) noexcept {
    if (m_op.phase != PkgInstallPhase::Transferring) {
        return false;
    }

    if (m_op.mode == PkgOperationMode::DirectInstall) {
        if (!m_backend) {
            m_op.phase = PkgInstallPhase::Failed;
            m_op.lastError = ErrorCode::NotImplemented;
            m_op.statusMessage = "Direct install backend missing.";
            recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::NotImplemented, m_op.statusMessage, log);
            return false;
        }
        u8 pct = 0;
        bool finished = false;
        std::string detail;
        const Result r = m_backend->stepInstall(pct, finished, detail, log);
        if (!r.ok()) {
            m_op.phase = PkgInstallPhase::Failed;
            m_op.lastError = r.code;
            m_op.statusMessage = detail.empty() ? "Direct install failed." : detail;
            recordHistory(storage, PkgInstallPhase::Failed, r.code, m_op.statusMessage, log);
            return false;
        }
        m_op.bytesProcessed = (m_op.totalBytes * static_cast<u64>(pct)) / 100ull;
        if (!detail.empty()) m_op.statusMessage = detail;
        if (finished) {
            m_op.bytesProcessed = m_op.totalBytes;
            m_op.phase = PkgInstallPhase::Completed;
            m_op.lastError = ErrorCode::Ok;
            recordHistory(storage, PkgInstallPhase::Completed, ErrorCode::Ok, m_op.statusMessage, log);
            return false;
        }
        return true;
    }

    // Bounded chunk streaming copy
    if (!m_srcFp || !m_dstFp) {
        closeStageHandles(true);
        m_op.phase = PkgInstallPhase::Failed;
        m_op.lastError = ErrorCode::IoReadFailed;
        m_op.statusMessage = "Staging stream closed unexpectedly.";
        recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::IoReadFailed, m_op.statusMessage, log);
        return false;
    }

    std::vector<u8> buf(kStageChunkBytes);
    bool eofReached = false;
    for (std::size_t c = 0; c < kChunksPerStep; ++c) {
        const std::size_t n = std::fread(buf.data(), 1, buf.size(), m_srcFp);
        if (n > 0) {
            const std::size_t w = std::fwrite(buf.data(), 1, n, m_dstFp);
            if (w != n) {
                closeStageHandles(true);
                m_op.phase = PkgInstallPhase::Failed;
                m_op.lastError = ErrorCode::DiskFull;
                m_op.statusMessage = "Write failed while staging PKG (disk full or I/O error).";
                recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::DiskFull, m_op.statusMessage, log);
                return false;
            }
            m_op.bytesProcessed += static_cast<u64>(n);
        }
        if (n < buf.size()) {
            if (std::ferror(m_srcFp)) {
                closeStageHandles(true);
                m_op.phase = PkgInstallPhase::Failed;
                m_op.lastError = ErrorCode::SourceUnavailable;
                m_op.statusMessage = "Source USB/PKG read interrupted during staging.";
                recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::SourceUnavailable, m_op.statusMessage, log);
                return false;
            }
            eofReached = true;
            break;
        }
    }

    if (!eofReached) {
        return true;
    }

    closeStageHandles(false);
    m_op.phase = PkgInstallPhase::Verifying;

    if (m_op.bytesProcessed != m_op.totalBytes) {
        std::remove(m_partPath.c_str());
        m_op.phase = PkgInstallPhase::Failed;
        m_op.lastError = ErrorCode::PkgTruncated;
        m_op.statusMessage = "Staged byte count mismatch; .part removed.";
        recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::PkgTruncated, m_op.statusMessage, log);
        return false;
    }

    std::string stagedSha;
    std::string srcSha;
    if (!Sha256::digestFileHex(m_partPath.c_str(), stagedSha) ||
        !Sha256::digestFileHex(m_op.sourcePath.c_str(), srcSha) ||
        !Sha256::equalsHexIgnoreCase(stagedSha, srcSha)) {
        std::remove(m_partPath.c_str());
        m_op.phase = PkgInstallPhase::Failed;
        m_op.lastError = ErrorCode::ChecksumMismatch;
        m_op.statusMessage = "Post-copy SHA-256 verification failed; .part removed.";
        recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::ChecksumMismatch, m_op.statusMessage, log);
        return false;
    }

    if (!m_op.expectedSha256.empty() && !Sha256::equalsHexIgnoreCase(stagedSha, m_op.expectedSha256)) {
        std::remove(m_partPath.c_str());
        m_op.phase = PkgInstallPhase::Failed;
        m_op.lastError = ErrorCode::ChecksumMismatch;
        m_op.statusMessage = "Expected SHA-256 mismatch; untrusted .part removed.";
        recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::ChecksumMismatch, m_op.statusMessage, log);
        return false;
    }

    m_op.computedSha256 = stagedSha;
    std::remove(m_op.destinationPath.c_str());
    if (std::rename(m_partPath.c_str(), m_op.destinationPath.c_str()) != 0) {
        std::remove(m_partPath.c_str());
        m_partPath.clear();
        m_op.phase = PkgInstallPhase::Failed;
        m_op.lastError = ErrorCode::IoWriteFailed;
        m_op.statusMessage = "Atomic rename failed after SHA-256 verification.";
        recordHistory(storage, PkgInstallPhase::Failed, ErrorCode::IoWriteFailed, m_op.statusMessage, log);
        return false;
    }
    m_partPath.clear();

    m_op.phase = PkgInstallPhase::Completed;
    m_op.lastError = ErrorCode::Ok;
    m_op.statusMessage = "Staged & verified. Open XMB Package Manager -> PS3 System Storage to install.";
    recordHistory(storage, PkgInstallPhase::Completed, ErrorCode::Ok, m_op.statusMessage, log);
    return false;
}

void PkgCenterModule::cancelOperation(const StorageEngine& storage, ErrorLog* log) noexcept {
    if (m_op.phase == PkgInstallPhase::Idle ||
        m_op.phase == PkgInstallPhase::Completed ||
        m_op.phase == PkgInstallPhase::Cancelled ||
        m_op.phase == PkgInstallPhase::Failed) {
        return;
    }

    if (m_op.mode == PkgOperationMode::DirectInstall && m_backend) {
        m_backend->cancelInstall(log);
    }
    closeStageHandles(true);
    m_op.phase = PkgInstallPhase::Cancelled;
    m_op.lastError = ErrorCode::NetworkCancelled;
    m_op.statusMessage = "Operation cancelled by user; temporary files cleaned.";
    recordHistory(storage, PkgInstallPhase::Cancelled, ErrorCode::NetworkCancelled, m_op.statusMessage, log);
}

void PkgCenterModule::dismissCompletedStatus() noexcept {
    if (!m_op.isBusy()) {
        m_op = PkgOperationStatus{};
    }
}

Result PkgCenterModule::enqueueAuthorizedPkgDownload(const std::string& title,
                                                     const std::string& sourceUrl,
                                                     const std::string& fileName,
                                                     u64 expectedSizeBytes,
                                                     const std::string& expectedSha256Hex,
                                                     DownloadQueue& queue,
                                                     const StorageEngine& storage,
                                                     u32& outJobId,
                                                     ErrorLog* log) noexcept {
    outJobId = 0;
    const std::string safeName = sanitizePkgFileName(fileName);
    std::string destDir = m_stagingDir.empty() ? storage.resolveAppPath("downloads") : m_stagingDir;
    ensureDirExists(destDir.c_str());
    if (!destDir.empty() && destDir.back() != '/') {
        destDir.push_back('/');
    }
    const std::string destPath = destDir + safeName;

    if (!CompatibilityLayer::isPathSafeForWrite(destPath.c_str(), false)) {
        return Result::fail(ErrorCode::SecurityPathBlocked);
    }

    for (const auto& job : queue.jobs()) {
        if (job.destinationPath == destPath &&
            (job.state == DownloadState::Queued ||
             job.state == DownloadState::Probing ||
             job.state == DownloadState::Downloading ||
             job.state == DownloadState::Verifying)) {
            return Result::fail(ErrorCode::PkgDuplicateRequest);
        }
    }

    if (expectedSizeBytes > 0 && m_spaceProbe) {
        u64 freeBytes = 0;
        if (m_spaceProbe->queryFreeBytes(m_stagingDir.c_str(), freeBytes) &&
            freeBytes < expectedSizeBytes + kSafetyMarginBytes) {
            if (log) {
                log->push(ErrorSeverity::Error, ErrorCode::InsufficientStorage, "pkg_center",
                          "Insufficient storage for authorized PKG download.");
            }
            return Result::fail(ErrorCode::InsufficientStorage);
        }
    }

    // Queue only: NEVER auto-installs downloaded packages without explicit user inspection & confirmation
    return queue.enqueue(title, sourceUrl, destPath, expectedSizeBytes, expectedSha256Hex, outJobId, log);
}

void PkgCenterModule::closeStageHandles(bool removePartFile) noexcept {
    if (m_srcFp) {
        std::fclose(m_srcFp);
        m_srcFp = nullptr;
    }
    if (m_dstFp) {
        std::fclose(m_dstFp);
        m_dstFp = nullptr;
    }
    if (removePartFile) {
        if (!m_partPath.empty() &&
            CompatibilityLayer::isPathSafeForWrite(m_partPath.c_str(), false)) {
            std::remove(m_partPath.c_str());
        }
        m_partPath.clear();
    }
}

void PkgCenterModule::recordHistory(const StorageEngine& storage,
                                    PkgInstallPhase outcome,
                                    ErrorCode err,
                                    const std::string& detail,
                                    ErrorLog* log) noexcept {
    PkgInstallHistoryEntry entry;
    entry.timestampEpoch = m_pendingTimestamp;
    entry.fileName = m_op.fileName;
    entry.titleId = m_op.titleId;
    entry.contentId = m_op.contentId;
    entry.sourceLabel = m_op.sourceLabel;
    entry.destinationPath = m_op.destinationPath;
    entry.operation = m_op.mode;
    entry.outcome = outcome;
    entry.errorCode = err;
    entry.detail = detail;

    m_history.insert(m_history.begin(), entry);
    if (m_history.size() > kMaxHistoryEntries) {
        m_history.resize(kMaxHistoryEntries);
    }

    const std::string histPath = storage.resolveAppPath(m_historyRelPath.c_str());
    saveHistory(storage, histPath.c_str(), log);
}

Result PkgCenterModule::loadHistory(const StorageEngine& storage, const char* path, ErrorLog* log) {
    std::string content;
    const Result r = storage.readTextFile(path, content, StorageEngine::kMaxConfigFileBytes, log);
    if (!r.ok()) return r;

    m_history.clear();
    std::size_t pos = 0;
    while (pos < content.size()) {
        std::size_t nl = content.find('\n', pos);
        if (nl == std::string::npos) nl = content.size();
        std::string line = content.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;

        std::vector<std::string> cols;
        std::size_t cStart = 0;
        while (cStart <= line.size()) {
            const std::size_t tab = line.find('\t', cStart);
            if (tab == std::string::npos) {
                cols.push_back(line.substr(cStart));
                break;
            }
            cols.push_back(line.substr(cStart, tab - cStart));
            cStart = tab + 1;
        }
        if (cols.size() < 10) continue;

        u64 ts = 0;
        u64 opRaw = 0;
        u64 outRaw = 0;
        u64 errRaw = 0;
        if (!parseU64Strict(cols[0], ts) ||
            !parseU64Strict(cols[6], opRaw) ||
            !parseU64Strict(cols[7], outRaw) ||
            !parseU64Strict(cols[8], errRaw)) {
            continue;
        }

        PkgInstallHistoryEntry e;
        e.timestampEpoch = ts;
        e.fileName = cols[1];
        e.titleId = cols[2];
        e.contentId = cols[3];
        e.sourceLabel = cols[4];
        e.destinationPath = cols[5];
        e.operation = (opRaw == static_cast<u64>(PkgOperationMode::DirectInstall))
                          ? PkgOperationMode::DirectInstall
                          : PkgOperationMode::StageToHddPackages;
        e.outcome = (outRaw <= static_cast<u64>(PkgInstallPhase::Failed))
                        ? static_cast<PkgInstallPhase>(outRaw)
                        : PkgInstallPhase::Failed;
        e.errorCode = static_cast<ErrorCode>(static_cast<u32>(errRaw));
        e.detail = cols[9];
        if (m_history.size() < kMaxHistoryEntries) {
            m_history.push_back(e);
        }
    }
    return Result::success();
}

Result PkgCenterModule::saveHistory(const StorageEngine& storage, const char* path, ErrorLog* log) const {
    std::string out = "# NEXUS_PKG_HISTORY_V1\n";
    for (const auto& e : m_history) {
        char headBuf[64];
        std::snprintf(headBuf, sizeof(headBuf), "%llu", static_cast<unsigned long long>(e.timestampEpoch));
        char tailBuf[64];
        std::snprintf(tailBuf, sizeof(tailBuf), "%u\t%u\t%u",
                      static_cast<unsigned>(e.operation),
                      static_cast<unsigned>(e.outcome),
                      static_cast<unsigned>(e.errorCode));
        out += std::string(headBuf) + "\t" +
               stripTabsAndNewlines(e.fileName) + "\t" +
               stripTabsAndNewlines(e.titleId) + "\t" +
               stripTabsAndNewlines(e.contentId) + "\t" +
               stripTabsAndNewlines(e.sourceLabel) + "\t" +
               stripTabsAndNewlines(e.destinationPath) + "\t" +
               std::string(tailBuf) + "\t" +
               stripTabsAndNewlines(e.detail) + "\n";
    }
    return storage.writeTextFileAtomic(path, out, false, log);
}

const char* PkgCenterModule::filterLocKey(PkgFilterMode f) noexcept {
    switch (f) {
        case PkgFilterMode::UsbOnly:    return "pkg_center.filter_usb";
        case PkgFilterMode::HddOnly:    return "pkg_center.filter_hdd";
        case PkgFilterMode::ValidOnly:  return "pkg_center.filter_valid";
        case PkgFilterMode::IssuesOnly: return "pkg_center.filter_issues";
        case PkgFilterMode::All:
        default:                        return "pkg_center.filter_all";
    }
}

const char* PkgCenterModule::sortLocKey(PkgSortMode s) noexcept {
    switch (s) {
        case PkgSortMode::SizeDesc: return "pkg_center.sort_size";
        case PkgSortMode::Source:   return "pkg_center.sort_source";
        case PkgSortMode::NameAsc:
        default:                    return "pkg_center.sort_name";
    }
}

const char* PkgCenterModule::phaseLocKey(PkgInstallPhase p) noexcept {
    switch (p) {
        case PkgInstallPhase::Confirming:   return "pkg_center.phase_confirm";
        case PkgInstallPhase::Validating:   return "pkg_center.phase_validating";
        case PkgInstallPhase::Transferring: return "pkg_center.phase_transferring";
        case PkgInstallPhase::Verifying:    return "pkg_center.phase_verifying";
        case PkgInstallPhase::Completed:    return "pkg_center.phase_completed";
        case PkgInstallPhase::Cancelled:    return "pkg_center.phase_cancelled";
        case PkgInstallPhase::Failed:       return "pkg_center.phase_failed";
        case PkgInstallPhase::Idle:
        default:                            return "pkg_center.phase_idle";
    }
}

const char* PkgCenterModule::modeLocKey(PkgOperationMode m) noexcept {
    switch (m) {
        case PkgOperationMode::DirectInstall:      return "pkg_center.mode_direct";
        case PkgOperationMode::StageToHddPackages:
        default:                                   return "pkg_center.mode_stage";
    }
}

} // namespace nexus
