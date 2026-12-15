#pragma once

#include "../core/nexus_types.hpp"

#include <array>
#include <cstddef>

namespace nexus {

class ErrorLog;

enum class RuntimeEnvironment : u8 {
    Unknown = 0,
    CfwCobra = 1,
    CfwStandard = 2,
    Hen = 3,
    HostSimulation = 4,
    DetectionUnavailable = 5
};

enum class FeatureAvailability : u8 {
    Supported = 0,
    Unsupported = 1,
    RequiresHenActivation = 2,
    RequiresCfw = 3,
    RequiresAdditionalDependency = 4,
    Unknown = 5
};

enum class NexusFeatureId : u8 {
    UserlandStorage = 0,
    NetworkHttp = 1,
    NetworkHttpsTls = 2,
    PkgBrowseAndValidate = 3,
    PkgXmbHddStaging = 4,
    PkgDirectInstall = 5,
    SystemFlashWrite = 6,
    HardwareTempTelemetry = 7,
    Count = 8
};

struct FeatureCapabilityEntry {
    NexusFeatureId id{NexusFeatureId::UserlandStorage};
    FeatureAvailability availability{FeatureAvailability::Unknown};
    const char* nameLocKey{""};
    const char* reason{""};
};

struct EnvironmentProbeSignals {
    bool isHostSimulation{false};
    bool hdd0Accessible{false};
    bool usb000Accessible{false};
    bool bdvdAccessible{false};
    bool flashAccessible{false};

    // Multi-signal HEN indicators (never relies on a single path alone)
    bool hasHenBin{false};            // /dev_hdd0/hen/PS3HEN.BIN
    bool hasHenPluginSprx{false};     // /dev_flash/vsh/module/hen_plugin.sprx
    bool hasHenEnableXml{false};      // /dev_hdd0/xmlhost/game_plugin/hen_enable.xml
    bool hasNoCobraPlugins{false};    // /dev_hdd0/boot_plugins_nocobra.txt

    // Multi-signal CFW / Cobra indicators
    bool hasStage2Cobra{false};       // /dev_flash/sys/stage2.bin or stage2.cex
    bool hasRebugFlash{false};        // /dev_flash/rebug
    bool hasBootPluginsTxt{false};    // /dev_hdd0/boot_plugins.txt
    bool hasCexFlashStructure{false}; // /dev_flash/vsh/module/vsh.self

    // Compile-time optional library flags
    bool hasCurlTls{false};
    bool hasFreeType{false};
    bool hasLibPng{false};
};

struct SystemCapabilities {
    RuntimeEnvironment environment{RuntimeEnvironment::Unknown};
    u32 flags{CAP_NONE};
    bool hdd0Available{false};
    bool usb000Available{false};
    bool bdvdAvailable{false};
    bool flashReadOnlyAvailable{false};
    bool cobraHeuristicDetected{false};
    bool cobraSyscallDetected{false};
    bool henDetected{false};
    bool ambiguousSignals{false};
    u8 henSignalCount{0};
    u8 cfwSignalCount{0};
};

class CompatibilityLayer {
public:
    static constexpr std::size_t kFeatureCount = static_cast<std::size_t>(NexusFeatureId::Count);

    CompatibilityLayer() noexcept = default;

    Result probe(ErrorLog* log = nullptr) noexcept;
    Result probeWithSignals(const EnvironmentProbeSignals& signals, ErrorLog* log = nullptr) noexcept;

    const SystemCapabilities& capabilities() const noexcept { return m_caps; }
    const std::array<FeatureCapabilityEntry, kFeatureCount>& featureMatrix() const noexcept {
        return m_features;
    }
    const FeatureCapabilityEntry& featureStatus(NexusFeatureId id) const noexcept;

    bool hasCapability(CapabilityFlags cap) const noexcept;
    bool isHenEnvironment() const noexcept { return m_caps.environment == RuntimeEnvironment::Hen; }
    bool isCfwEnvironment() const noexcept {
        return m_caps.environment == RuntimeEnvironment::CfwCobra ||
               m_caps.environment == RuntimeEnvironment::CfwStandard;
    }
    const char* environmentName() const noexcept;

    static const char* availabilityLocKey(FeatureAvailability a) noexcept;
    static const char* availabilityLabel(FeatureAvailability a) noexcept;

    // Security & path guards: prevents traversal and blocks writes to /dev_flash*
    static bool isPathTraversalSafe(const char* path) noexcept;
    static bool isFlashPath(const char* path) noexcept;
    static bool isPathSafeForRead(const char* path) noexcept;
    static bool isPathSafeForWrite(const char* path, bool allowSystemWrite = false) noexcept;

private:
    void rebuildFeatureMatrix(const EnvironmentProbeSignals& signals) noexcept;

    SystemCapabilities m_caps{};
    std::array<FeatureCapabilityEntry, kFeatureCount> m_features{};
    bool m_probed{false};
};

} // namespace nexus
