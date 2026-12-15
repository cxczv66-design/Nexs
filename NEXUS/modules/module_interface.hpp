#pragma once

#include "../source/core/nexus_types.hpp"

namespace nexus {

class CoreEngine;
class GraphicsEngine;
class LocalizationEngine;
struct PadState;

enum class ModuleId : u8 {
    HomeDashboard = 0,
    NexusStore,
    FreePlay,
    GameLibrary,
    DownloadManager,
    PkgManager,
    DiscManager,
    FileManager,
    ModManager,
    SaveManager,
    UpdateCenter,
    CoverStudio,
    SystemCenter,
    StorageAnalyzer,
    BackupCenter,
    ThemeEngine,
    NetworkCenter,
    FavoritesRecent,
    Count
};

struct ModuleMetadata {
    ModuleId id;
    const char* key;           // Localization key, e.g. "module.store"
    u32 requiredCapabilities;  // Bitmask from nexus::CapabilityFlags
    bool implementedInM1;
};

class INexusModule {
public:
    virtual ~INexusModule() = default;
    virtual ModuleMetadata metadata() const = 0;
    virtual Result onAttach(CoreEngine& engine) = 0;
    virtual void onDetach() = 0;
    virtual void onUpdate(const PadState& pad, float dtSeconds) = 0;
    virtual void onRender(GraphicsEngine& gfx, const LocalizationEngine& loc) = 0;
};

} // namespace nexus
