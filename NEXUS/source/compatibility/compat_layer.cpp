#include "compat_layer.hpp"
#include "../core/nexus_error.hpp"

#include <cstring>
#include <sys/stat.h>

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <sys/process.h>
#endif

namespace nexus {

namespace {

#if !defined(NEXUS_HOST_BUILD)
bool pathExists(const char* path) noexcept {
    if (!path || path[0] == '\0') return false;
    struct stat st {};
    return ::stat(path, &st) == 0;
}
#endif

bool startsWithNoCase(const char* str, const char* prefix) noexcept {
    if (!str || !prefix) return false;
    while (*prefix != '\0') {
        char a = *str;
        char b = *prefix;
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b) return false;
        ++str;
        ++prefix;
    }
    return true;
}

} // namespace

Result CompatibilityLayer::probe(ErrorLog* log) noexcept {
    EnvironmentProbeSignals sig{};

#if defined(NEXUS_HAS_CURL)
    sig.hasCurlTls = true;
#endif
#if defined(NEXUS_HAS_FREETYPE)
    sig.hasFreeType = true;
#endif
#if defined(NEXUS_HAS_LIBPNG)
    sig.hasLibPng = true;
#endif

#if defined(NEXUS_HOST_BUILD)
    sig.isHostSimulation = true;
    sig.hdd0Accessible = true;
#else
    sig.isHostSimulation = false;
    sig.hdd0Accessible = pathExists("/dev_hdd0");
    sig.usb000Accessible = pathExists("/dev_usb000");
    sig.bdvdAccessible = pathExists("/dev_bdvd");
    sig.flashAccessible = pathExists("/dev_flash");

    // Multi-signal non-destructive HEN checks
    sig.hasHenBin = pathExists("/dev_hdd0/hen/PS3HEN.BIN") ||
                    pathExists("/dev_usb000/PS3HEN.BIN");
    sig.hasHenPluginSprx = pathExists("/dev_flash/vsh/module/hen_plugin.sprx");
    sig.hasHenEnableXml = pathExists("/dev_hdd0/xmlhost/game_plugin/hen_enable.xml") ||
                          pathExists("/dev_hdd0/hen/hen_enable.xml");
    sig.hasNoCobraPlugins = pathExists("/dev_hdd0/boot_plugins_nocobra.txt");

    // Multi-signal non-destructive CFW / Cobra checks
    sig.hasStage2Cobra = pathExists("/dev_flash/sys/stage2.bin") ||
                         pathExists("/dev_flash/sys/stage2.cex");
    sig.hasRebugFlash = pathExists("/dev_flash/rebug");
    sig.hasBootPluginsTxt = pathExists("/dev_hdd0/boot_plugins.txt");
    sig.hasCexFlashStructure = pathExists("/dev_flash/vsh/module/vsh.self");
#endif

    return probeWithSignals(sig, log);
}

Result CompatibilityLayer::probeWithSignals(const EnvironmentProbeSignals& signals,
                                            ErrorLog* log) noexcept {
    m_caps = SystemCapabilities{};
    m_caps.hdd0Available = signals.hdd0Accessible;
    m_caps.usb000Available = signals.usb000Accessible;
    m_caps.bdvdAvailable = signals.bdvdAccessible;
    m_caps.flashReadOnlyAvailable = signals.flashAccessible;

    if (m_caps.hdd0Available) {
        m_caps.flags |= (CAP_HDD0_READ | CAP_HDD0_WRITE);
    }
    if (m_caps.usb000Available) {
        m_caps.flags |= CAP_USB_ACCESS;
    }
    if (m_caps.bdvdAvailable) {
        m_caps.flags |= CAP_BDVD_READ;
    }

    if (signals.isHostSimulation) {
        m_caps.environment = RuntimeEnvironment::HostSimulation;
        m_caps.flags |= CAP_NETWORK_HTTP;
        rebuildFeatureMatrix(signals);
        m_probed = true;
        if (log) {
            log->push(ErrorSeverity::Info, ErrorCode::Ok, "compat",
                      "Initialized host simulation environment.");
        }
        return Result::success();
    }

    if (!signals.hdd0Accessible && !signals.flashAccessible) {
        m_caps.environment = RuntimeEnvironment::DetectionUnavailable;
        rebuildFeatureMatrix(signals);
        m_probed = true;
        if (log) {
            log->push(ErrorSeverity::Warning, ErrorCode::UnsupportedEnvironment, "compat",
                      "PS3 filesystem roots unavailable; environment detection unavailable.");
        }
        return Result::success();
    }

    u8 henSignals = 0;
    if (signals.hasHenBin) ++henSignals;
    if (signals.hasHenPluginSprx) ++henSignals;
    if (signals.hasHenEnableXml) ++henSignals;
    if (signals.hasNoCobraPlugins) ++henSignals;

    u8 cfwSignals = 0;
    if (signals.hasStage2Cobra) ++cfwSignals;
    if (signals.hasRebugFlash) ++cfwSignals;
    if (signals.hasBootPluginsTxt) ++cfwSignals;

    m_caps.henSignalCount = henSignals;
    m_caps.cfwSignalCount = cfwSignals;

    // Require multi-signal clarity; never guess when HEN and CFW markers conflict.
    if (henSignals > 0 && cfwSignals > 0) {
        m_caps.ambiguousSignals = true;
        m_caps.environment = RuntimeEnvironment::Unknown;
    } else if (henSignals >= 2 || (signals.hasHenPluginSprx && signals.hasHenBin)) {
        m_caps.henDetected = true;
        m_caps.environment = RuntimeEnvironment::Hen;
    } else if (cfwSignals >= 1) {
        m_caps.environment = signals.hasStage2Cobra || signals.hasRebugFlash
                                 ? RuntimeEnvironment::CfwCobra
                                 : RuntimeEnvironment::CfwStandard;
        m_caps.cobraHeuristicDetected = (m_caps.environment == RuntimeEnvironment::CfwCobra);
        m_caps.cobraSyscallDetected = false;
    } else if (henSignals == 1) {
        // Single filesystem heuristic alone is insufficient: report Unknown rather than guessing.
        m_caps.environment = RuntimeEnvironment::Unknown;
    } else if (signals.hdd0Accessible && signals.flashAccessible && signals.hasCexFlashStructure) {
        // Unverified standard/generic GameOS userland without Cobra/HEN markers -> Unknown
        m_caps.environment = RuntimeEnvironment::Unknown;
    } else {
        m_caps.environment = RuntimeEnvironment::Unknown;
    }

    m_caps.flags |= CAP_NETWORK_HTTP;
    rebuildFeatureMatrix(signals);
    m_probed = true;

    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "compat",
                  "Non-destructive CFW/HEN multi-signal probe completed.");
    }
    return Result::success();
}

void CompatibilityLayer::rebuildFeatureMatrix(const EnvironmentProbeSignals& signals) noexcept {
    const RuntimeEnvironment env = m_caps.environment;

    const FeatureAvailability storageAvail =
        (env == RuntimeEnvironment::DetectionUnavailable)
            ? FeatureAvailability::Unknown
            : (m_caps.hdd0Available ? FeatureAvailability::Supported
                                    : FeatureAvailability::Unsupported);

    const FeatureAvailability httpAvail =
        (env == RuntimeEnvironment::DetectionUnavailable)
            ? FeatureAvailability::Unknown
            : FeatureAvailability::Supported;

    const FeatureAvailability httpsAvail =
        (env == RuntimeEnvironment::DetectionUnavailable)
            ? FeatureAvailability::Unknown
            : (signals.hasCurlTls ? FeatureAvailability::Supported
                                  : FeatureAvailability::RequiresAdditionalDependency);

    const FeatureAvailability pkgBrowseAvail =
        (env == RuntimeEnvironment::DetectionUnavailable)
            ? FeatureAvailability::Unknown
            : FeatureAvailability::Supported;

    FeatureAvailability pkgStageAvail = FeatureAvailability::Unknown;
    if (env == RuntimeEnvironment::Hen) {
        pkgStageAvail = m_caps.hdd0Available
                            ? FeatureAvailability::RequiresHenActivation
                            : FeatureAvailability::Unsupported;
    } else if (env == RuntimeEnvironment::CfwCobra ||
               env == RuntimeEnvironment::CfwStandard ||
               env == RuntimeEnvironment::HostSimulation) {
        pkgStageAvail = m_caps.hdd0Available
                            ? FeatureAvailability::Supported
                            : FeatureAvailability::Unsupported;
    } else if (env == RuntimeEnvironment::DetectionUnavailable) {
        pkgStageAvail = FeatureAvailability::Unknown;
    } else {
        pkgStageAvail = m_caps.hdd0Available
                            ? FeatureAvailability::Unknown
                            : FeatureAvailability::Unsupported;
    }

    // Standard PSL1GHT userland does not provide a documented direct silent PKG install API
    // without VSH XMB plugin IPC or unverified LV2 syscalls.
    const FeatureAvailability pkgDirectAvail = FeatureAvailability::Unsupported;

    // /dev_flash* writes remain strictly blocked across all firmware targets.
    const FeatureAvailability flashWriteAvail = FeatureAvailability::Unsupported;

    // Hardware CELL/RSX sensors require Cobra/CFW LV2 calls and are unsafe on HEN.
    const FeatureAvailability tempAvail =
        (env == RuntimeEnvironment::CfwCobra || env == RuntimeEnvironment::CfwStandard)
            ? FeatureAvailability::RequiresCfw
            : FeatureAvailability::Unsupported;

    m_features[0] = FeatureCapabilityEntry{
        NexusFeatureId::UserlandStorage,
        storageAvail,
        "compat.feat_storage",
        "HDD0/USB userland file access via PSL1GHT sys_fs"
    };
    m_features[1] = FeatureCapabilityEntry{
        NexusFeatureId::NetworkHttp,
        httpAvail,
        "compat.feat_http",
        "Non-blocking HTTP via libnet/libnetctl"
    };
    m_features[2] = FeatureCapabilityEntry{
        NexusFeatureId::NetworkHttpsTls,
        httpsAvail,
        "compat.feat_https",
        signals.hasCurlTls
            ? "Verified TLS via libcurl + mbedTLS/PolarSSL"
            : "Requires libcurl + mbedTLS/PolarSSL in PORTLIBS_PPU"
    };
    m_features[3] = FeatureCapabilityEntry{
        NexusFeatureId::PkgBrowseAndValidate,
        pkgBrowseAvail,
        "compat.feat_pkg_validate",
        "Read-only .pkg header, size, and streaming SHA-256 checks"
    };
    m_features[4] = FeatureCapabilityEntry{
        NexusFeatureId::PkgXmbHddStaging,
        pkgStageAvail,
        "compat.feat_pkg_stage",
        (env == RuntimeEnvironment::Hen)
            ? "Stages verified PKG to /dev_hdd0/packages; requires HEN enabled for XMB install"
            : "Stages verified PKG to /dev_hdd0/packages for XMB Package Manager"
    };
    m_features[5] = FeatureCapabilityEntry{
        NexusFeatureId::PkgDirectInstall,
        pkgDirectAvail,
        "compat.feat_pkg_direct",
        "No documented PSL1GHT userland direct-install API; use XMB Package Manager"
    };
    m_features[6] = FeatureCapabilityEntry{
        NexusFeatureId::SystemFlashWrite,
        flashWriteAvail,
        "compat.feat_flash_write",
        "Hard-blocked by NEXUS flash write protection guard"
    };
    m_features[7] = FeatureCapabilityEntry{
        NexusFeatureId::HardwareTempTelemetry,
        tempAvail,
        "compat.feat_telemetry",
        "Not queried in userland without verified safe API"
    };
}

const FeatureCapabilityEntry& CompatibilityLayer::featureStatus(NexusFeatureId id) const noexcept {
    const std::size_t idx = static_cast<std::size_t>(id);
    if (idx < kFeatureCount) {
        return m_features[idx];
    }
    return m_features[0];
}

bool CompatibilityLayer::hasCapability(CapabilityFlags cap) const noexcept {
    return (m_caps.flags & static_cast<u32>(cap)) == static_cast<u32>(cap);
}

const char* CompatibilityLayer::environmentName() const noexcept {
    switch (m_caps.environment) {
        case RuntimeEnvironment::CfwCobra:             return "CFW (Cobra)";
        case RuntimeEnvironment::CfwStandard:          return "CFW (Standard)";
        case RuntimeEnvironment::Hen:                  return "PS3HEN";
        case RuntimeEnvironment::HostSimulation:       return "Host Simulation";
        case RuntimeEnvironment::DetectionUnavailable: return "Detection Unavailable";
        case RuntimeEnvironment::Unknown:
        default:                                       return "Unknown";
    }
}

const char* CompatibilityLayer::availabilityLocKey(FeatureAvailability a) noexcept {
    switch (a) {
        case FeatureAvailability::Supported:                    return "compat.avail_supported";
        case FeatureAvailability::Unsupported:                  return "compat.avail_unsupported";
        case FeatureAvailability::RequiresHenActivation:        return "compat.avail_req_hen";
        case FeatureAvailability::RequiresCfw:                  return "compat.avail_req_cfw";
        case FeatureAvailability::RequiresAdditionalDependency: return "compat.avail_req_dep";
        case FeatureAvailability::Unknown:
        default:                                                return "compat.avail_unknown";
    }
}

const char* CompatibilityLayer::availabilityLabel(FeatureAvailability a) noexcept {
    switch (a) {
        case FeatureAvailability::Supported:                    return "Supported";
        case FeatureAvailability::Unsupported:                  return "Unsupported";
        case FeatureAvailability::RequiresHenActivation:        return "Requires HEN Activation";
        case FeatureAvailability::RequiresCfw:                  return "Requires CFW";
        case FeatureAvailability::RequiresAdditionalDependency: return "Requires Dependency";
        case FeatureAvailability::Unknown:
        default:                                                return "Unknown";
    }
}

bool CompatibilityLayer::isPathTraversalSafe(const char* path) noexcept {
    if (!path || path[0] == '\0') return false;
    // Reject any ".." path segment
    const char* p = path;
    while (*p != '\0') {
        if (p[0] == '.' && p[1] == '.') {
            const bool atStart = (p == path) || (p[-1] == '/' || p[-1] == '\\');
            const bool atEnd = (p[2] == '\0') || (p[2] == '/' || p[2] == '\\');
            if (atStart && atEnd) {
                return false;
            }
        }
        ++p;
    }
    return true;
}

bool CompatibilityLayer::isFlashPath(const char* path) noexcept {
    if (!path) return false;
    while (path[0] == '/' && path[1] == '/') {
        ++path;
    }
    return startsWithNoCase(path, "/dev_flash") ||
           startsWithNoCase(path, "/dev_blind") ||
           startsWithNoCase(path, "/dev_rewrite");
}

bool CompatibilityLayer::isPathSafeForRead(const char* path) noexcept {
    return isPathTraversalSafe(path);
}

bool CompatibilityLayer::isPathSafeForWrite(const char* path, bool allowSystemWrite) noexcept {
    if (!isPathTraversalSafe(path)) return false;
    if (!allowSystemWrite && isFlashPath(path)) return false;
    return true;
}

} // namespace nexus
