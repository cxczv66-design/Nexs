#pragma once

#include "../../modules/dashboard/dashboard_module.hpp"
#include "../../modules/free_play/free_play_module.hpp"
#include "../../modules/game_library/game_library.hpp"
#include "../../modules/pkg_center/pkg_center_module.hpp"
#include "../../modules/store/store_module.hpp"
#include "../../modules/system_center/system_center.hpp"
#include "../compatibility/compat_layer.hpp"
#include "../font/font_engine.hpp"
#include "../graphics/graphics_engine.hpp"
#include "../image/image_loader.hpp"
#include "../localization/localization_engine.hpp"
#include "../navigation/navigation_engine.hpp"
#include "../navigation/pad_input.hpp"
#include "../network/download_job.hpp"
#include "../network/network_engine.hpp"
#include "../storage/storage_engine.hpp"
#include "../theme/theme_engine.hpp"
#include "../ui/ui_renderer.hpp"
#include "nexus_config.hpp"
#include "nexus_error.hpp"
#include "nexus_types.hpp"

namespace nexus {

class CoreEngine {
public:
    static constexpr const char* kAppTitleId = "NEXUS0001";

    CoreEngine() noexcept = default;
    ~CoreEngine() noexcept;

    Result init(INetworkTransport* customNetworkTransport = nullptr) noexcept;
    void run() noexcept;
    void requestExit() noexcept { m_running = false; }
    void shutdown() noexcept;

    void stepFrame(float dtSeconds) noexcept;
    void renderFrame() noexcept;
    void injectInputForTest(bool connected, u32 rawButtons, u8 rawStickX, u8 rawStickY, float dtSeconds) noexcept;

    const ErrorLog& errorLog() const noexcept { return m_errorLog; }
    const CompatibilityLayer& compat() const noexcept { return m_compat; }
    CompatibilityLayer& mutableCompat() noexcept { return m_compat; }
    const StorageEngine& storage() const noexcept { return m_storage; }
    const ConfigManager& config() const noexcept { return m_config; }
    const ThemeEngine& theme() const noexcept { return m_theme; }
    const LocalizationEngine& localization() const noexcept { return m_localization; }
    const NavigationEngine& navigation() const noexcept { return m_navigation; }
    const GraphicsEngine& graphics() const noexcept { return m_graphics; }
    const NetworkEngine& network() const noexcept { return m_network; }
    NetworkEngine& mutableNetwork() noexcept { return m_network; }
    const StoreModule& store() const noexcept { return m_store; }
    StoreModule& mutableStore() noexcept { return m_store; }
    const FreePlayModule& freePlay() const noexcept { return m_freePlay; }
    const PkgCenterModule& pkgCenter() const noexcept { return m_pkgCenter; }
    PkgCenterModule& mutablePkgCenter() noexcept { return m_pkgCenter; }
    const DownloadQueue& downloads() const noexcept { return m_downloads; }
    DownloadQueue& mutableDownloads() noexcept { return m_downloads; }
    const GameLibrary& library() const noexcept { return m_library; }
    GameLibrary& mutableLibrary() noexcept { return m_library; }
    const SystemCenter& systemCenter() const noexcept { return m_systemCenter; }
    const DashboardModule& dashboard() const noexcept { return m_dashboard; }
    DashboardModule& mutableDashboard() noexcept { return m_dashboard; }
    float lastFrameMs() const noexcept { return m_lastFrameMs; }

private:
    void toggleLanguage() noexcept;
    void handleDashboardAction(DashboardAction action) noexcept;

    ErrorLog m_errorLog;
    CompatibilityLayer m_compat;
    StorageEngine m_storage;
    ConfigManager m_config;
    ThemeEngine m_theme;
    LocalizationEngine m_localization;
    GraphicsEngine m_graphics;
    FontEngine m_font;
    TextureCache m_textures;
    UiRenderer m_ui;
    NetworkEngine m_network;
    DownloadQueue m_downloads;
    PadInput m_pad;
    NavigationEngine m_navigation;
    GameLibrary m_library;
    StoreModule m_store;
    FreePlayModule m_freePlay;
    PkgCenterModule m_pkgCenter;
    SystemCenter m_systemCenter;
    DashboardModule m_dashboard;

    bool m_initialized{false};
    bool m_running{false};
    bool m_scanSavePending{false};
    u64 m_frameCounter{0};
    float m_lastFrameMs{16.6f};
};

} // namespace nexus
