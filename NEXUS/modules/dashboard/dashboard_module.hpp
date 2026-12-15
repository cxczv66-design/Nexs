#pragma once

#include "../../source/core/nexus_config.hpp"
#include "../../source/core/nexus_types.hpp"
#include "../../source/font/font_engine.hpp"
#include "../../source/graphics/graphics_engine.hpp"
#include "../../source/image/image_loader.hpp"
#include "../../source/localization/localization_engine.hpp"
#include "../../source/navigation/pad_input.hpp"
#include "../../source/network/download_job.hpp"
#include "../../source/network/network_engine.hpp"
#include "../../source/theme/theme_engine.hpp"
#include "../../source/ui/ui_renderer.hpp"
#include "../free_play/free_play_module.hpp"
#include "../game_library/game_library.hpp"
#include "../pkg_center/pkg_center_module.hpp"
#include "../store/store_module.hpp"
#include "../system_center/system_center.hpp"

#include <string>

namespace nexus {

enum class DashboardSection : u8 {
    Home = 0,
    Store = 1,
    FreePlay = 2,
    MyGames = 3,
    Downloads = 4,
    PkgCenter = 5,
    DiscCenter = 6,
    FileManager = 7,
    SystemCenter = 8,
    Settings = 9,
    Count = 10
};

enum class FocusZone : u8 {
    Rail = 0,
    Content = 1
};

enum class PkgCenterView : u8 {
    Browser = 0,
    Details = 1,
    History = 2
};

enum class DashboardAction : u8 {
    None = 0,
    SwitchLanguage,
    SaveConfig,
    SaveTheme,
    RescanLibrary,
    RefreshSystemInfo,
    ToggleFavoriteSelected,
    MarkPlayedSelected,
    RefreshStoreCatalog,
    QueueSelectedStoreDownload,
    RefreshNetworkState,
    RefreshPkgCenter,
    InspectSelectedPkgHash,
    RequestStageSelectedPkg,
    RequestDirectInstallSelectedPkg,
    ConfirmPkgOperation,
    CancelPkgOperation,
    DismissPkgResult
};

struct DashboardRuntimeContext {
    CompatibilityLayer& compat;
    ThemeEngine& theme;
    ConfigManager& config;
    LocalizationEngine& localization;
    GameLibrary& library;
    SystemCenter& systemCenter;
    NetworkEngine& network;
    StoreModule& store;
    FreePlayModule& freePlay;
    PkgCenterModule& pkgCenter;
    DownloadQueue& downloads;
    TextureCache& textures;
    FontEngine& font;
    UiRenderer& ui;
    float lastFrameMs{16.6f};
};

class DashboardModule {
public:
    static constexpr std::size_t kSectionCount = static_cast<std::size_t>(DashboardSection::Count);
    static constexpr std::size_t kContextItemCount = 5;
    static constexpr std::size_t kSettingsRowCount = 11;

    DashboardModule() noexcept = default;

    DashboardSection activeSection() const noexcept { return m_section; }
    std::size_t activeSectionIndex() const noexcept { return static_cast<std::size_t>(m_section); }
    FocusZone focusZone() const noexcept { return m_focusZone; }
    bool isContextMenuOpen() const noexcept { return m_contextOpen; }
    std::size_t contextIndex() const noexcept { return m_contextIndex; }
    std::size_t settingsRowIndex() const noexcept { return m_settingsIndex; }
    std::size_t libraryCardIndex() const noexcept { return m_librarySelectedIndex; }
    LibraryFilterMode libraryFilter() const noexcept { return m_libFilter; }
    GameRegion libraryRegion() const noexcept { return m_libRegion; }
    LibrarySortMode librarySort() const noexcept { return m_libSort; }
    const std::string& searchQuery() const noexcept { return m_libSearchQuery; }

    StoreCategoryFilter storeCategory() const noexcept { return m_storeCategory; }
    const std::string& storeSearchQuery() const noexcept { return m_storeSearchQuery; }
    std::size_t storeCardIndex() const noexcept { return m_storeSelectedIndex; }
    bool isStoreDetailOpen() const noexcept { return m_storeDetailOpen; }

    FreePlayCategoryFilter freePlayCategory() const noexcept { return m_freePlayCategory; }
    const std::string& freePlaySearchQuery() const noexcept { return m_freePlaySearchQuery; }
    std::size_t freePlayCardIndex() const noexcept { return m_freePlaySelectedIndex; }
    bool isFreePlayDetailOpen() const noexcept { return m_freePlayDetailOpen; }

    PkgCenterView pkgView() const noexcept { return m_pkgView; }
    PkgFilterMode pkgFilter() const noexcept { return m_pkgFilter; }
    PkgSortMode pkgSort() const noexcept { return m_pkgSort; }
    const std::string& pkgSearchQuery() const noexcept { return m_pkgSearchQuery; }
    std::size_t pkgSelectedIndex() const noexcept { return m_pkgSelectedIndex; }

    void setSection(DashboardSection section) noexcept;
    void setFocusZone(FocusZone zone) noexcept { m_focusZone = zone; }
    void setContextMenuOpen(bool open) noexcept;
    void setSearchQuery(const std::string& q) { m_libSearchQuery = q; m_librarySelectedIndex = 0; }
    void setStoreSearchQuery(const std::string& q) { m_storeSearchQuery = q; m_storeSelectedIndex = 0; }
    void setFreePlaySearchQuery(const std::string& q) { m_freePlaySearchQuery = q; m_freePlaySelectedIndex = 0; }
    void setPkgSearchQuery(const std::string& q) { m_pkgSearchQuery = q; m_pkgSelectedIndex = 0; }

    DashboardAction handleInput(const PadState& pad,
                                DashboardRuntimeContext& ctx,
                                u64 currentEpochSeconds) noexcept;

    void render(GraphicsEngine& gfx, DashboardRuntimeContext& ctx) noexcept;

    static const char* sectionLocKey(DashboardSection sec) noexcept;
    static IconId sectionIcon(DashboardSection sec) noexcept;
    static bool isSectionImplemented(DashboardSection sec) noexcept;
    static const char* sectionTargetMilestone(DashboardSection sec) noexcept;

private:
    void renderTopBar(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                      const Rect& safe, bool rtl) noexcept;
    void renderLeftRail(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                        const Rect& railRect, bool rtl) noexcept;
    void renderHomeSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                           const Rect& body, bool rtl) noexcept;
    void renderStoreSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                            const Rect& body, bool rtl) noexcept;
    void renderStoreDetailModal(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                const Rect& safe, bool rtl) noexcept;
    void renderFreePlaySection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                               const Rect& body, bool rtl) noexcept;
    void renderFreePlayDetailModal(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                   const Rect& safe, bool rtl) noexcept;
    void renderPkgCenterSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                const Rect& body, bool rtl) noexcept;
    void renderPkgOperationModal(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                 const Rect& safe, bool rtl) noexcept;
    void renderLibrarySection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                              const Rect& body, bool rtl) noexcept;
    void renderSystemSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                             const Rect& body, bool rtl) noexcept;
    void renderSettingsSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                               const Rect& body, bool rtl) noexcept;
    void renderInDevSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                            const Rect& body, bool rtl) noexcept;
    void renderBottomBar(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                         const Rect& safe, bool rtl) noexcept;
    void renderContextMenu(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                           const Rect& safe, bool rtl) noexcept;

    DashboardAction handleHomeInput(const PadState& pad, DashboardRuntimeContext& ctx) noexcept;
    DashboardAction handleStoreInput(const PadState& pad, DashboardRuntimeContext& ctx) noexcept;
    DashboardAction handleFreePlayInput(const PadState& pad, DashboardRuntimeContext& ctx) noexcept;
    DashboardAction handlePkgCenterInput(const PadState& pad, DashboardRuntimeContext& ctx) noexcept;
    DashboardAction handleLibraryInput(const PadState& pad, DashboardRuntimeContext& ctx,
                                       u64 currentEpochSeconds) noexcept;
    DashboardAction handleSettingsInput(const PadState& pad, DashboardRuntimeContext& ctx) noexcept;

    DashboardSection m_section{DashboardSection::Home};
    FocusZone m_focusZone{FocusZone::Rail};
    bool m_contextOpen{false};
    std::size_t m_contextIndex{0};

    std::size_t m_homeActionIndex{0};
    std::size_t m_settingsIndex{0};

    // Game Library UI state
    std::size_t m_librarySelectedIndex{0};
    std::size_t m_libraryScrollRow{0};
    LibraryFilterMode m_libFilter{LibraryFilterMode::All};
    GameRegion m_libRegion{GameRegion::All};
    LibrarySortMode m_libSort{LibrarySortMode::Alphabetical};
    std::string m_libSearchQuery;
    std::size_t m_searchCycleIdx{0};

    // Store UI state
    StoreCategoryFilter m_storeCategory{StoreCategoryFilter::All};
    std::string m_storeSearchQuery;
    std::size_t m_storeSearchIdx{0};
    std::size_t m_storeSelectedIndex{0};
    bool m_storeDetailOpen{false};

    // Free Play UI state
    FreePlayCategoryFilter m_freePlayCategory{FreePlayCategoryFilter::All};
    std::string m_freePlaySearchQuery;
    std::size_t m_freePlaySearchIdx{0};
    std::size_t m_freePlaySelectedIndex{0};
    bool m_freePlayDetailOpen{false};

    // PKG Center UI state
    PkgCenterView m_pkgView{PkgCenterView::Browser};
    PkgFilterMode m_pkgFilter{PkgFilterMode::All};
    PkgSortMode m_pkgSort{PkgSortMode::NameAsc};
    std::string m_pkgSearchQuery;
    std::size_t m_pkgSelectedIndex{0};
    std::size_t m_pkgHistoryScroll{0};
};

} // namespace nexus
