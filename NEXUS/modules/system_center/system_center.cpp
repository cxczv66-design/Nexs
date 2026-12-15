#include "system_center.hpp"
#include "../../source/core/nexus_error.hpp"

#include <cstdio>
#include <sys/stat.h>

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <ppu-lv2.h>
#include <sys/file.h>
#else
#include <sys/statvfs.h>
#endif

namespace nexus {

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
namespace {

bool usbPathExists(const char* path) noexcept {
    if (!path) return false;
    struct stat st {};
    return ::stat(path, &st) == 0;
}

s32 ps3FsGetFreeSize(const char* path, u32* blockSize, u64* freeBlocks) noexcept {
    lv2syscall3(840,
                reinterpret_cast<u64>(path),
                reinterpret_cast<u64>(blockSize),
                reinterpret_cast<u64>(freeBlocks));
    return_to_user_prog(s32);
}

} // namespace
#endif

const char* SystemCenter::confidenceLocKey(ConfidenceLevel level) noexcept {
    switch (level) {
        case ConfidenceLevel::High:      return "system.conf_high";
        case ConfidenceLevel::Medium:    return "system.conf_medium";
        case ConfidenceLevel::Low:       return "system.conf_low";
        case ConfidenceLevel::Simulated:
        default:                         return "system.conf_simulated";
    }
}

std::string SystemCenter::formatStorageGb(u64 freeBytes, u64 totalBytes, bool hasTotal) {
    char buf[64];
    const double freeGb = static_cast<double>(freeBytes) / (1024.0 * 1024.0 * 1024.0);
    if (hasTotal && totalBytes > 0) {
        const double totalGb = static_cast<double>(totalBytes) / (1024.0 * 1024.0 * 1024.0);
        std::snprintf(buf, sizeof(buf), "%.1f GB Free / %.1f GB", freeGb, totalGb);
    } else {
        std::snprintf(buf, sizeof(buf), "%.1f GB Free", freeGb);
    }
    return std::string(buf);
}

void SystemCenter::refresh(const CompatibilityLayer& compat,
                           const DisplayInfo& display,
                           const NetworkEngine& network,
                           ErrorLog* log) {
    m_snapshot = SystemInfoSnapshot{};
    m_snapshot.appVersion = kAppVersion;

    const SystemCapabilities& caps = compat.capabilities();
    m_snapshot.compatEnvironment = compat.environmentName();
    m_snapshot.detectedEnv = caps.environment;

#if defined(NEXUS_HOST_BUILD)
    (void)caps;
    m_snapshot.consoleModel = "Host Workstation (Simulation)";
    m_snapshot.firmwareInfo = "POSIX Host Target (Non-PS3)";
    m_snapshot.compatConfidence = ConfidenceLevel::Simulated;
    m_snapshot.compatOrigin = DataOrigin::Simulated;

    struct statvfs sv {};
    if (::statvfs(".", &sv) == 0 && sv.f_frsize > 0) {
        m_snapshot.hddKnown = true;
        m_snapshot.hddFreeBytes = static_cast<u64>(sv.f_bavail) * static_cast<u64>(sv.f_frsize);
        m_snapshot.hddTotalBytes = static_cast<u64>(sv.f_blocks) * static_cast<u64>(sv.f_frsize);
        m_snapshot.hddSummary = formatStorageGb(m_snapshot.hddFreeBytes, m_snapshot.hddTotalBytes, true);
        m_snapshot.hddOrigin = DataOrigin::Measured;
    } else {
        m_snapshot.hddKnown = false;
        m_snapshot.hddSummary = "Unavailable";
        m_snapshot.hddOrigin = DataOrigin::Unavailable;
    }
    m_snapshot.usbOrigin = DataOrigin::Simulated;
    m_snapshot.displayOrigin = DataOrigin::Simulated;
#else
    m_snapshot.consoleModel = "PlayStation 3 (Userland model probe N/A)";
    m_snapshot.firmwareInfo = "GameOS Userland (FW probe N/A)";

    if (caps.environment == RuntimeEnvironment::Hen) {
        m_snapshot.compatConfidence = (caps.henSignalCount >= 2) ? ConfidenceLevel::High : ConfidenceLevel::Medium;
        m_snapshot.compatOrigin = DataOrigin::Heuristic;
    } else if (caps.environment == RuntimeEnvironment::CfwCobra) {
        m_snapshot.compatConfidence = caps.cobraSyscallDetected ? ConfidenceLevel::High
                                    : (caps.cobraHeuristicDetected ? ConfidenceLevel::Medium : ConfidenceLevel::Low);
        m_snapshot.compatOrigin = caps.cobraSyscallDetected ? DataOrigin::Measured : DataOrigin::Heuristic;
    } else if (caps.environment == RuntimeEnvironment::CfwStandard) {
        m_snapshot.compatConfidence = ConfidenceLevel::Low;
        m_snapshot.compatOrigin = DataOrigin::Heuristic;
    } else if (caps.environment == RuntimeEnvironment::DetectionUnavailable) {
        m_snapshot.compatConfidence = ConfidenceLevel::Low;
        m_snapshot.compatOrigin = DataOrigin::Unavailable;
    } else {
        m_snapshot.compatConfidence = ConfidenceLevel::Low;
        m_snapshot.compatOrigin = DataOrigin::Unavailable;
    }

    u32 blockSize = 0;
    u64 freeBlocks = 0;
    if (caps.hdd0Available && ps3FsGetFreeSize("/dev_hdd0", &blockSize, &freeBlocks) == 0) {
        m_snapshot.hddKnown = true;
        m_snapshot.hddFreeBytes = static_cast<u64>(blockSize) * freeBlocks;
        m_snapshot.hddTotalBytes = 0;
        m_snapshot.hddSummary = formatStorageGb(m_snapshot.hddFreeBytes, 0, false);
        m_snapshot.hddOrigin = DataOrigin::Measured;
    } else {
        m_snapshot.hddKnown = false;
        m_snapshot.hddSummary = "Unavailable";
        m_snapshot.hddOrigin = DataOrigin::Unavailable;
    }

    for (int i = 0; i < 8; ++i) {
        char usbPath[24];
        std::snprintf(usbPath, sizeof(usbPath), "/dev_usb00%d", i);
        if (usbPathExists(usbPath)) {
            m_snapshot.usbDevices.push_back(std::string(usbPath));
        }
    }
    m_snapshot.usbOrigin = DataOrigin::Measured;
    m_snapshot.displayOrigin = DataOrigin::Measured;
#endif

    char resBuf[64];
    std::snprintf(resBuf, sizeof(resBuf), "%ux%u XRGB8 (%s)",
                  display.width, display.height, display.is1080p ? "1080p" : "720p");
    m_snapshot.displaySummary = resBuf;

    switch (network.status()) {
        case NetworkStatus::Ready:
            m_snapshot.networkSummary = network.supportsHttps() ? "Online (HTTPS)" : "Online (HTTP)";
            m_snapshot.networkOrigin = DataOrigin::Measured;
            break;
        case NetworkStatus::Offline:
            m_snapshot.networkSummary = "Offline";
            m_snapshot.networkOrigin = DataOrigin::Measured;
            break;
        case NetworkStatus::Initializing:
            m_snapshot.networkSummary = "Initializing";
            m_snapshot.networkOrigin = DataOrigin::Measured;
            break;
        case NetworkStatus::Error:
            m_snapshot.networkSummary = "Network Error";
            m_snapshot.networkOrigin = DataOrigin::Measured;
            break;
        case NetworkStatus::NotInitialized:
        default:
            m_snapshot.networkSummary = "Network Idle";
            m_snapshot.networkOrigin = DataOrigin::Unavailable;
            break;
    }

    // Strict honesty: never fabricate CELL/RSX temperatures without a verified safe API
    m_snapshot.temperatureAvailable = false;
    m_snapshot.tempOrigin = DataOrigin::Unavailable;
    m_snapshot.temperatureSummary = "Unavailable (No safe verified userland API enabled)";

    if (log) {
        log->push(ErrorSeverity::Info, ErrorCode::Ok, "system",
                  "Read-only SystemCenter snapshot refreshed.");
    }
}

} // namespace nexus
