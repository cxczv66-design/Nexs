#pragma once

#include "../../source/compatibility/compat_layer.hpp"
#include "../../source/core/nexus_types.hpp"
#include "../../source/graphics/graphics_engine.hpp"
#include "../../source/network/network_engine.hpp"
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;

enum class ConfidenceLevel : u8 {
    Simulated = 0,
    Low = 1,
    Medium = 2,
    High = 3
};

enum class DataOrigin : u8 {
    Measured = 0,
    Heuristic = 1,
    Unavailable = 2,
    Simulated = 3
};

struct SystemInfoSnapshot {
    std::string consoleModel;
    std::string firmwareInfo;
    std::string compatEnvironment;
    ConfidenceLevel compatConfidence{ConfidenceLevel::Low};
    DataOrigin compatOrigin{DataOrigin::Unavailable};
    std::string hddSummary;
    u64 hddFreeBytes{0};
    u64 hddTotalBytes{0};
    bool hddKnown{false};
    DataOrigin hddOrigin{DataOrigin::Unavailable};
    std::vector<std::string> usbDevices;
    DataOrigin usbOrigin{DataOrigin::Unavailable};
    std::string displaySummary;
    DataOrigin displayOrigin{DataOrigin::Unavailable};
    std::string appVersion;
    std::string networkSummary;
    DataOrigin networkOrigin{DataOrigin::Unavailable};
    RuntimeEnvironment detectedEnv{RuntimeEnvironment::Unknown};
    std::string temperatureSummary;
    bool temperatureAvailable{false};
    DataOrigin tempOrigin{DataOrigin::Unavailable};
};

class SystemCenter {
public:
    static constexpr const char* kAppVersion = "NEXUS v0.4.0 (M04 PKG Center)";

    SystemCenter() noexcept = default;

    void refresh(const CompatibilityLayer& compat,
                 const DisplayInfo& display,
                 const NetworkEngine& network,
                 ErrorLog* log = nullptr);

    const SystemInfoSnapshot& snapshot() const noexcept { return m_snapshot; }

    static const char* confidenceLocKey(ConfidenceLevel level) noexcept;
    static std::string formatStorageGb(u64 freeBytes, u64 totalBytes, bool hasTotal);

private:
    SystemInfoSnapshot m_snapshot{};
};

} // namespace nexus
