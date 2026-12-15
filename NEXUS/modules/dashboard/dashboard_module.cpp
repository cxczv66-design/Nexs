#include "dashboard_module.hpp"
#include "../../source/localization/arabic_shaper.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>

namespace nexus {

namespace {

constexpr const char* kSearchQuickPresets[] = {
    "", "A", "D", "G", "L", "M", "S", "T"
};

std::string formatCurrentClock() {
    const std::time_t now = std::time(nullptr);
    std::tm tmVal{};
#if defined(_WIN32)
    localtime_s(&tmVal, &now);
#else
    localtime_r(&now, &tmVal);
#endif
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", tmVal.tm_hour, tmVal.tm_min);
    return std::string(buf);
}

Color mixPanelColor(Color c, u8 brightness) noexcept {
    Color out = GraphicsEngine::scaleColorBrightness(c, brightness);
    out.a = c.a;
    return out;
}

} // namespace

const char* DashboardModule::sectionLocKey(DashboardSection sec) noexcept {
    switch (sec) {
        case DashboardSection::Home:         return "nav.home";
        case DashboardSection::Store:        return "nav.store";
        case DashboardSection::FreePlay:     return "nav.free_play";
        case DashboardSection::MyGames:      return "nav.my_games";
        case DashboardSection::Downloads:    return "nav.downloads";
        case DashboardSection::PkgCenter:    return "nav.pkg_center";
        case DashboardSection::DiscCenter:   return "nav.disc_center";
        case DashboardSection::FileManager:  return "nav.file_manager";
        case DashboardSection::SystemCenter: return "nav.system_center";
        case DashboardSection::Settings:     return "nav.settings";
        default:                             return "nav.home";
    }
}

IconId DashboardModule::sectionIcon(DashboardSection sec) noexcept {
    switch (sec) {
        case DashboardSection::Home:         return IconId::Home;
        case DashboardSection::Store:        return IconId::Store;
        case DashboardSection::FreePlay:     return IconId::FreePlay;
        case DashboardSection::MyGames:      return IconId::Library;
        case DashboardSection::Downloads:    return IconId::Downloads;
        case DashboardSection::PkgCenter:    return IconId::Pkg;
        case DashboardSection::DiscCenter:   return IconId::Disc;
        case DashboardSection::FileManager:  return IconId::Files;
        case DashboardSection::SystemCenter: return IconId::System;
        case DashboardSection::Settings:
        default:                             return IconId::Settings;
    }
}

bool DashboardModule::isSectionImplemented(DashboardSection sec) noexcept {
    return sec == DashboardSection::Home ||
           sec == DashboardSection::Store ||
           sec == DashboardSection::FreePlay ||
           sec == DashboardSection::MyGames ||
           sec == DashboardSection::PkgCenter ||
           sec == DashboardSection::SystemCenter ||
           sec == DashboardSection::Settings;
}

const char* DashboardModule::sectionTargetMilestone(DashboardSection sec) noexcept {
    switch (sec) {
        case DashboardSection::PkgCenter:
        case DashboardSection::Downloads:
        case DashboardSection::DiscCenter:
        case DashboardSection::FileManager:
            return "Milestone 04";
        case DashboardSection::Store:
        case DashboardSection::FreePlay:
            return "Milestone 03";
        default:
            return "Milestone 02";
    }
}

void DashboardModule::setSection(DashboardSection section) noexcept {
    m_section = section;
    m_librarySelectedIndex = 0;
    m_libraryScrollRow = 0;
    m_storeSelectedIndex = 0;
    m_storeDetailOpen = false;
    m_freePlaySelectedIndex = 0;
    m_freePlayDetailOpen = false;
    m_pkgView = PkgCenterView::Browser;
    m_pkgSelectedIndex = 0;
    m_pkgHistoryScroll = 0;
    m_settingsIndex = 0;
    m_homeActionIndex = 0;
    if (!isSectionImplemented(m_section)) {
        m_focusZone = FocusZone::Rail;
    }
}

void DashboardModule::setContextMenuOpen(bool open) noexcept {
    m_contextOpen = open;
    if (open) {
        m_contextIndex = 0;
    }
}

DashboardAction DashboardModule::handleInput(const PadState& pad,
                                             DashboardRuntimeContext& ctx,
                                             u64 currentEpochSeconds) noexcept {
    const bool rtl = ctx.localization.isRtl();

    if (pad.isPressed(PadButton::Triangle)) {
        setContextMenuOpen(!m_contextOpen);
        return DashboardAction::None;
    }

    if (pad.isPressed(PadButton::Square)) {
        return DashboardAction::SwitchLanguage;
    }

    if (m_contextOpen) {
        if (pad.isNavTriggered(PadButton::Up)) {
            m_contextIndex = (m_contextIndex + kContextItemCount - 1) % kContextItemCount;
        } else if (pad.isNavTriggered(PadButton::Down)) {
            m_contextIndex = (m_contextIndex + 1) % kContextItemCount;
        } else if (pad.isPressed(PadButton::Circle)) {
            m_contextOpen = false;
        } else if (pad.isPressed(PadButton::Cross)) {
            const std::size_t idx = m_contextIndex;
            m_contextOpen = false;
            if (idx == 0) return DashboardAction::RescanLibrary;
            if (idx == 1) return DashboardAction::SwitchLanguage;
            if (idx == 2) {
                ctx.theme.cyclePreset(1);
                return DashboardAction::SaveTheme;
            }
            if (idx == 3) {
                return DashboardAction::ToggleFavoriteSelected;
            }
        }
        return DashboardAction::None;
    }

    // L1 / R1 always switches sections quickly
    if (pad.isPressed(PadButton::L1)) {
        const std::size_t cur = static_cast<std::size_t>(m_section);
        setSection(static_cast<DashboardSection>((cur + kSectionCount - 1) % kSectionCount));
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::R1)) {
        const std::size_t cur = static_cast<std::size_t>(m_section);
        setSection(static_cast<DashboardSection>((cur + 1) % kSectionCount));
        return DashboardAction::None;
    }

    const PadButton enterContentBtn = rtl ? PadButton::Left : PadButton::Right;
    const PadButton exitContentBtn  = rtl ? PadButton::Right : PadButton::Left;

    if (m_focusZone == FocusZone::Rail) {
        if (pad.isNavTriggered(PadButton::Down)) {
            const std::size_t cur = static_cast<std::size_t>(m_section);
            setSection(static_cast<DashboardSection>((cur + 1) % kSectionCount));
        } else if (pad.isNavTriggered(PadButton::Up)) {
            const std::size_t cur = static_cast<std::size_t>(m_section);
            setSection(static_cast<DashboardSection>((cur + kSectionCount - 1) % kSectionCount));
        } else if (pad.isPressed(enterContentBtn) || pad.isPressed(PadButton::Cross)) {
            if (isSectionImplemented(m_section)) {
                m_focusZone = FocusZone::Content;
            }
        }
        return DashboardAction::None;
    }

    // FocusZone::Content
    if (m_section == DashboardSection::Store && m_storeDetailOpen) {
        return handleStoreInput(pad, ctx);
    }
    if (m_section == DashboardSection::FreePlay && m_freePlayDetailOpen) {
        return handleFreePlayInput(pad, ctx);
    }
    if (m_section == DashboardSection::PkgCenter &&
        (ctx.pkgCenter.operationStatus().phase != PkgInstallPhase::Idle ||
         m_pkgView != PkgCenterView::Browser)) {
        return handlePkgCenterInput(pad, ctx);
    }

    if (pad.isPressed(PadButton::Circle)) {
        m_focusZone = FocusZone::Rail;
        return DashboardAction::None;
    }

    if (m_section == DashboardSection::Home) {
        if (pad.isPressed(exitContentBtn) && m_homeActionIndex == 0) {
            m_focusZone = FocusZone::Rail;
            return DashboardAction::None;
        }
        return handleHomeInput(pad, ctx);
    }
    if (m_section == DashboardSection::Store) {
        return handleStoreInput(pad, ctx);
    }
    if (m_section == DashboardSection::FreePlay) {
        return handleFreePlayInput(pad, ctx);
    }
    if (m_section == DashboardSection::MyGames) {
        return handleLibraryInput(pad, ctx, currentEpochSeconds);
    }
    if (m_section == DashboardSection::PkgCenter) {
        return handlePkgCenterInput(pad, ctx);
    }
    if (m_section == DashboardSection::SystemCenter) {
        if (pad.isPressed(exitContentBtn)) {
            m_focusZone = FocusZone::Rail;
        } else if (pad.isPressed(PadButton::Cross)) {
            return DashboardAction::RefreshSystemInfo;
        }
        return DashboardAction::None;
    }
    if (m_section == DashboardSection::Settings) {
        return handleSettingsInput(pad, ctx);
    }

    // Safety focus recovery if somehow focused inside an unimplemented section
    m_focusZone = FocusZone::Rail;
    return DashboardAction::None;
}

DashboardAction DashboardModule::handleHomeInput(const PadState& pad,
                                                 DashboardRuntimeContext& ctx) noexcept {
    const bool rtl = ctx.localization.isRtl();
    const PadButton nextBtn = rtl ? PadButton::Left : PadButton::Right;
    const PadButton prevBtn = rtl ? PadButton::Right : PadButton::Left;

    if (pad.isNavTriggered(nextBtn)) {
        m_homeActionIndex = (m_homeActionIndex + 1) % 4;
    } else if (pad.isNavTriggered(prevBtn)) {
        m_homeActionIndex = (m_homeActionIndex + 3) % 4;
    } else if (pad.isPressed(PadButton::Cross)) {
        if (m_homeActionIndex == 0) {
            setSection(DashboardSection::MyGames);
            return DashboardAction::RescanLibrary;
        }
        if (m_homeActionIndex == 1) {
            setSection(DashboardSection::SystemCenter);
            return DashboardAction::RefreshSystemInfo;
        }
        if (m_homeActionIndex == 2) {
            setSection(DashboardSection::Settings);
            return DashboardAction::None;
        }
        if (m_homeActionIndex == 3) {
            return DashboardAction::SwitchLanguage;
        }
    }
    return DashboardAction::None;
}

DashboardAction DashboardModule::handleStoreInput(const PadState& pad,
                                                  DashboardRuntimeContext& ctx) noexcept {
    const bool rtl = ctx.localization.isRtl();
    const PadButton nextBtn = rtl ? PadButton::Left : PadButton::Right;
    const PadButton prevBtn = rtl ? PadButton::Right : PadButton::Left;

    if (m_storeDetailOpen) {
        if (pad.isPressed(PadButton::Circle)) {
            m_storeDetailOpen = false;
            return DashboardAction::None;
        }
        if (pad.isPressed(PadButton::Cross)) {
            return DashboardAction::QueueSelectedStoreDownload;
        }
        return DashboardAction::None;
    }

    if (pad.isPressed(PadButton::L2)) {
        const u8 nextC = static_cast<u8>((static_cast<u8>(m_storeCategory) + 1) % 5);
        m_storeCategory = static_cast<StoreCategoryFilter>(nextC);
        m_storeSelectedIndex = 0;
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::Select)) {
        constexpr const char* kStorePresets[] = {"", "Cell", "SFO", "Theme", "PSL1GHT"};
        constexpr std::size_t kCount = sizeof(kStorePresets) / sizeof(kStorePresets[0]);
        m_storeSearchIdx = (m_storeSearchIdx + 1) % kCount;
        m_storeSearchQuery = kStorePresets[m_storeSearchIdx];
        m_storeSelectedIndex = 0;
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::R2)) {
        return DashboardAction::RefreshStoreCatalog;
    }

    const std::vector<std::size_t> items = ctx.store.queryIndices(m_storeCategory, m_storeSearchQuery);
    if (items.empty()) {
        if (pad.isPressed(prevBtn)) {
            m_focusZone = FocusZone::Rail;
        } else if (pad.isPressed(PadButton::Cross)) {
            return DashboardAction::RefreshStoreCatalog;
        }
        return DashboardAction::None;
    }

    if (m_storeSelectedIndex >= items.size()) {
        m_storeSelectedIndex = items.size() - 1;
    }

    constexpr std::size_t kCols = 3;
    if (pad.isNavTriggered(nextBtn)) {
        if (m_storeSelectedIndex + 1 < items.size()) ++m_storeSelectedIndex;
    } else if (pad.isNavTriggered(prevBtn)) {
        if (m_storeSelectedIndex % kCols == 0) {
            m_focusZone = FocusZone::Rail;
            return DashboardAction::None;
        }
        if (m_storeSelectedIndex > 0) --m_storeSelectedIndex;
    } else if (pad.isNavTriggered(PadButton::Down)) {
        if (m_storeSelectedIndex + kCols < items.size()) {
            m_storeSelectedIndex += kCols;
        } else {
            m_storeSelectedIndex = items.size() - 1;
        }
    } else if (pad.isNavTriggered(PadButton::Up)) {
        if (m_storeSelectedIndex >= kCols) {
            m_storeSelectedIndex -= kCols;
        } else {
            m_storeSelectedIndex = 0;
        }
    } else if (pad.isPressed(PadButton::Cross)) {
        m_storeDetailOpen = true;
    }

    return DashboardAction::None;
}

DashboardAction DashboardModule::handleFreePlayInput(const PadState& pad,
                                                     DashboardRuntimeContext& ctx) noexcept {
    const bool rtl = ctx.localization.isRtl();
    const PadButton nextBtn = rtl ? PadButton::Left : PadButton::Right;
    const PadButton prevBtn = rtl ? PadButton::Right : PadButton::Left;

    if (m_freePlayDetailOpen) {
        if (pad.isPressed(PadButton::Circle)) {
            m_freePlayDetailOpen = false;
        }
        return DashboardAction::None;
    }

    if (pad.isPressed(PadButton::L2)) {
        const u8 nextC = static_cast<u8>((static_cast<u8>(m_freePlayCategory) + 1) % 7);
        m_freePlayCategory = static_cast<FreePlayCategoryFilter>(nextC);
        m_freePlaySelectedIndex = 0;
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::Select)) {
        constexpr const char* kFpPresets[] = {"", "Homebrew", "Public", "Open", "Browser", "Stream"};
        constexpr std::size_t kCount = sizeof(kFpPresets) / sizeof(kFpPresets[0]);
        m_freePlaySearchIdx = (m_freePlaySearchIdx + 1) % kCount;
        m_freePlaySearchQuery = kFpPresets[m_freePlaySearchIdx];
        m_freePlaySelectedIndex = 0;
        return DashboardAction::None;
    }

    const std::vector<std::size_t> items = ctx.freePlay.queryIndices(m_freePlayCategory, m_freePlaySearchQuery);
    if (items.empty()) {
        if (pad.isPressed(prevBtn)) {
            m_focusZone = FocusZone::Rail;
        }
        return DashboardAction::None;
    }

    if (m_freePlaySelectedIndex >= items.size()) {
        m_freePlaySelectedIndex = items.size() - 1;
    }

    constexpr std::size_t kCols = 3;
    if (pad.isNavTriggered(nextBtn)) {
        if (m_freePlaySelectedIndex + 1 < items.size()) ++m_freePlaySelectedIndex;
    } else if (pad.isNavTriggered(prevBtn)) {
        if (m_freePlaySelectedIndex % kCols == 0) {
            m_focusZone = FocusZone::Rail;
            return DashboardAction::None;
        }
        if (m_freePlaySelectedIndex > 0) --m_freePlaySelectedIndex;
    } else if (pad.isNavTriggered(PadButton::Down)) {
        if (m_freePlaySelectedIndex + kCols < items.size()) {
            m_freePlaySelectedIndex += kCols;
        } else {
            m_freePlaySelectedIndex = items.size() - 1;
        }
    } else if (pad.isNavTriggered(PadButton::Up)) {
        if (m_freePlaySelectedIndex >= kCols) {
            m_freePlaySelectedIndex -= kCols;
        } else {
            m_freePlaySelectedIndex = 0;
        }
    } else if (pad.isPressed(PadButton::Cross)) {
        m_freePlayDetailOpen = true;
    }

    return DashboardAction::None;
}

DashboardAction DashboardModule::handlePkgCenterInput(const PadState& pad,
                                                      DashboardRuntimeContext& ctx) noexcept {
    const bool rtl = ctx.localization.isRtl();
    const PadButton prevBtn = rtl ? PadButton::Right : PadButton::Left;

    const PkgOperationStatus& op = ctx.pkgCenter.operationStatus();
    if (op.phase != PkgInstallPhase::Idle) {
        if (op.phase == PkgInstallPhase::Confirming) {
            if (pad.isPressed(PadButton::Cross)) {
                return DashboardAction::ConfirmPkgOperation;
            }
            if (pad.isPressed(PadButton::Circle)) {
                return DashboardAction::CancelPkgOperation;
            }
            return DashboardAction::None;
        }
        if (op.isBusy()) {
            if (pad.isPressed(PadButton::Circle)) {
                return DashboardAction::CancelPkgOperation;
            }
            return DashboardAction::None;
        }
        if (pad.isPressed(PadButton::Cross) || pad.isPressed(PadButton::Circle)) {
            return DashboardAction::DismissPkgResult;
        }
        return DashboardAction::None;
    }

    if (m_pkgView == PkgCenterView::History) {
        const std::size_t hCount = ctx.pkgCenter.history().size();
        if (pad.isPressed(PadButton::Circle) || pad.isPressed(PadButton::Start)) {
            m_pkgView = PkgCenterView::Browser;
            return DashboardAction::None;
        }
        if (pad.isNavTriggered(PadButton::Down) && m_pkgHistoryScroll + 1 < hCount) {
            ++m_pkgHistoryScroll;
        } else if (pad.isNavTriggered(PadButton::Up) && m_pkgHistoryScroll > 0) {
            --m_pkgHistoryScroll;
        }
        return DashboardAction::None;
    }

    if (m_pkgView == PkgCenterView::Details) {
        if (pad.isPressed(PadButton::Circle)) {
            m_pkgView = PkgCenterView::Browser;
            return DashboardAction::None;
        }
        if (pad.isPressed(PadButton::R2)) {
            return DashboardAction::InspectSelectedPkgHash;
        }
        if (pad.isPressed(PadButton::Cross)) {
            return DashboardAction::RequestStageSelectedPkg;
        }
        if (pad.isPressed(PadButton::L2)) {
            return DashboardAction::RequestDirectInstallSelectedPkg;
        }
        return DashboardAction::None;
    }

    // Browser view
    if (pad.isPressed(PadButton::L2)) {
        const u8 nextF = static_cast<u8>((static_cast<u8>(m_pkgFilter) + 1) % 5);
        m_pkgFilter = static_cast<PkgFilterMode>(nextF);
        m_pkgSelectedIndex = 0;
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::R2)) {
        const u8 nextS = static_cast<u8>((static_cast<u8>(m_pkgSort) + 1) % 3);
        m_pkgSort = static_cast<PkgSortMode>(nextS);
        m_pkgSelectedIndex = 0;
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::Start)) {
        m_pkgView = PkgCenterView::History;
        m_pkgHistoryScroll = 0;
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::Select)) {
        return DashboardAction::RefreshPkgCenter;
    }

    const std::vector<std::size_t> items = ctx.pkgCenter.queryIndices(
        m_pkgFilter, m_pkgSort, m_pkgSearchQuery);
    if (items.empty()) {
        if (pad.isPressed(prevBtn)) {
            m_focusZone = FocusZone::Rail;
        } else if (pad.isPressed(PadButton::Cross)) {
            return DashboardAction::RefreshPkgCenter;
        }
        return DashboardAction::None;
    }

    if (m_pkgSelectedIndex >= items.size()) {
        m_pkgSelectedIndex = items.size() - 1;
    }

    if (pad.isNavTriggered(PadButton::Down)) {
        if (m_pkgSelectedIndex + 1 < items.size()) {
            ++m_pkgSelectedIndex;
        }
    } else if (pad.isNavTriggered(PadButton::Up)) {
        if (m_pkgSelectedIndex > 0) {
            --m_pkgSelectedIndex;
        }
    } else if (pad.isPressed(prevBtn)) {
        m_focusZone = FocusZone::Rail;
    } else if (pad.isPressed(PadButton::Cross)) {
        m_pkgView = PkgCenterView::Details;
    }

    return DashboardAction::None;
}

DashboardAction DashboardModule::handleLibraryInput(const PadState& pad,
                                                    DashboardRuntimeContext& ctx,
                                                    u64 currentEpochSeconds) noexcept {
    const bool rtl = ctx.localization.isRtl();
    const PadButton nextBtn = rtl ? PadButton::Left : PadButton::Right;
    const PadButton prevBtn = rtl ? PadButton::Right : PadButton::Left;

    if (pad.isPressed(PadButton::L2)) {
        const u8 nextF = static_cast<u8>((static_cast<u8>(m_libFilter) + 1) % 3);
        m_libFilter = static_cast<LibraryFilterMode>(nextF);
        m_librarySelectedIndex = 0;
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::R2)) {
        const u8 nextS = static_cast<u8>((static_cast<u8>(m_libSort) + 1) % 3);
        m_libSort = static_cast<LibrarySortMode>(nextS);
        m_librarySelectedIndex = 0;
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::Select)) {
        constexpr std::size_t kPresetCount = sizeof(kSearchQuickPresets) / sizeof(kSearchQuickPresets[0]);
        m_searchCycleIdx = (m_searchCycleIdx + 1) % kPresetCount;
        m_libSearchQuery = kSearchQuickPresets[m_searchCycleIdx];
        m_librarySelectedIndex = 0;
        return DashboardAction::None;
    }
    if (pad.isPressed(PadButton::Start)) {
        const u8 nextR = static_cast<u8>((static_cast<u8>(m_libRegion) + 1) % 5);
        m_libRegion = static_cast<GameRegion>(nextR);
        m_librarySelectedIndex = 0;
        return DashboardAction::None;
    }

    const std::vector<std::size_t> items = ctx.library.queryIndices(
        m_libFilter, m_libRegion, m_libSearchQuery, m_libSort);

    if (items.empty()) {
        if (pad.isPressed(PadButton::Cross)) {
            return DashboardAction::RescanLibrary;
        }
        if (pad.isPressed(prevBtn)) {
            m_focusZone = FocusZone::Rail;
        }
        return DashboardAction::None;
    }

    if (m_librarySelectedIndex >= items.size()) {
        m_librarySelectedIndex = items.size() - 1;
    }

    constexpr std::size_t kCols = 3;
    if (pad.isNavTriggered(nextBtn)) {
        if (m_librarySelectedIndex + 1 < items.size()) {
            ++m_librarySelectedIndex;
        }
    } else if (pad.isNavTriggered(prevBtn)) {
        if (m_librarySelectedIndex % kCols == 0) {
            m_focusZone = FocusZone::Rail;
            return DashboardAction::None;
        }
        if (m_librarySelectedIndex > 0) {
            --m_librarySelectedIndex;
        }
    } else if (pad.isNavTriggered(PadButton::Down)) {
        if (m_librarySelectedIndex + kCols < items.size()) {
            m_librarySelectedIndex += kCols;
        } else {
            m_librarySelectedIndex = items.size() - 1;
        }
    } else if (pad.isNavTriggered(PadButton::Up)) {
        if (m_librarySelectedIndex >= kCols) {
            m_librarySelectedIndex -= kCols;
        } else {
            // Cycle Region filter when pressing Up on top row? Let's keep clean row clamping
            m_librarySelectedIndex = 0;
        }
    } else if (pad.isPressed(PadButton::Cross)) {
        const LibraryGame& sel = ctx.library.games()[items[m_librarySelectedIndex]];
        ctx.library.markPlayed(sel.titleId, currentEpochSeconds);
        return DashboardAction::MarkPlayedSelected;
    }

    return DashboardAction::None;
}

DashboardAction DashboardModule::handleSettingsInput(const PadState& pad,
                                                     DashboardRuntimeContext& ctx) noexcept {
    const bool rtl = ctx.localization.isRtl();
    const PadButton incBtn = rtl ? PadButton::Left : PadButton::Right;
    const PadButton decBtn = rtl ? PadButton::Right : PadButton::Left;

    if (pad.isNavTriggered(PadButton::Down)) {
        m_settingsIndex = (m_settingsIndex + 1) % kSettingsRowCount;
        return DashboardAction::None;
    }
    if (pad.isNavTriggered(PadButton::Up)) {
        m_settingsIndex = (m_settingsIndex + kSettingsRowCount - 1) % kSettingsRowCount;
        return DashboardAction::None;
    }

    i32 delta = 0;
    if (pad.isNavTriggered(incBtn) || pad.isPressed(PadButton::Cross)) {
        delta = 1;
    } else if (pad.isNavTriggered(decBtn)) {
        delta = -1;
    }

    if (delta == 0) return DashboardAction::None;

    switch (m_settingsIndex) {
        case 0:
            ctx.theme.cyclePreset(delta);
            return DashboardAction::SaveTheme;
        case 1:
            ctx.theme.cyclePrimaryColor(delta);
            return DashboardAction::SaveTheme;
        case 2:
            ctx.theme.cycleSecondaryColor(delta);
            return DashboardAction::SaveTheme;
        case 3:
            ctx.theme.cycleBackgroundStyle(delta);
            return DashboardAction::SaveTheme;
        case 4:
            ctx.theme.adjustAnimationIntensity(delta * 25);
            return DashboardAction::SaveTheme;
        case 5:
            ctx.theme.adjustBrightness(delta * 10);
            return DashboardAction::SaveTheme;
        case 6:
            ctx.theme.toggleUiSfx();
            return DashboardAction::SaveTheme;
        case 7:
            return DashboardAction::SwitchLanguage;
        case 8: {
            const u8 cur = static_cast<u8>(ctx.config.data().videoMode);
            const u8 next = static_cast<u8>((cur + (delta > 0 ? 1 : 2)) % 3);
            ctx.config.mutableData().videoMode = static_cast<PreferredVideoMode>(next);
            return DashboardAction::SaveConfig;
        }
        case 9: {
            const i32 dz = static_cast<i32>(ctx.config.data().analogDeadzone) + delta * 4;
            ctx.config.mutableData().analogDeadzone = ConfigManager::clampDeadzone(dz);
            return DashboardAction::SaveConfig;
        }
        case 10:
            if (pad.isPressed(PadButton::Cross)) {
                ctx.theme.resetToRecoveryDefault();
                return DashboardAction::SaveTheme;
            }
            return DashboardAction::None;
        default:
            return DashboardAction::None;
    }
}

void DashboardModule::render(GraphicsEngine& gfx, DashboardRuntimeContext& ctx) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool drawGrid = (th.backgroundStyle == BackgroundStyle::MidnightGrid);
    const Color top = GraphicsEngine::scaleColorBrightness(th.bgTop, th.brightnessPercent);
    const Color bottom = GraphicsEngine::scaleColorBrightness(th.bgBottom, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);

    gfx.clearGradientBackdrop(top, bottom, pri, sec, drawGrid);
    ctx.ui.drawParticles(gfx, th);

    const Rect safe = gfx.safeAreaRect(ctx.config.data().overscanPercent);
    const bool rtl = ctx.localization.isRtl();
    const bool hd1080 = gfx.display().is1080p;

    renderTopBar(gfx, ctx, safe, rtl);

    const i32 topBarH = hd1080 ? 74 : 54;
    const i32 bottomBarH = hd1080 ? 52 : 40;
    const i32 vGap = hd1080 ? 16 : 10;
    const i32 hGap = hd1080 ? 20 : 14;

    const i32 bodyY = safe.y + topBarH + vGap;
    const i32 bodyH = safe.h - topBarH - bottomBarH - 2 * vGap;
    const i32 railW = hd1080 ? 290 : 210;
    const i32 contentW = safe.w - railW - hGap;

    const Rect railRect{rtl ? (safe.x + contentW + hGap) : safe.x, bodyY, railW, bodyH};
    const Rect contentRect{rtl ? safe.x : (safe.x + railW + hGap), bodyY, contentW, bodyH};

    renderLeftRail(gfx, ctx, railRect, rtl);

    gfx.setScissor(contentRect);
    switch (m_section) {
        case DashboardSection::Home:
            renderHomeSection(gfx, ctx, contentRect, rtl);
            break;
        case DashboardSection::Store:
            renderStoreSection(gfx, ctx, contentRect, rtl);
            break;
        case DashboardSection::FreePlay:
            renderFreePlaySection(gfx, ctx, contentRect, rtl);
            break;
        case DashboardSection::MyGames:
            renderLibrarySection(gfx, ctx, contentRect, rtl);
            break;
        case DashboardSection::PkgCenter:
            renderPkgCenterSection(gfx, ctx, contentRect, rtl);
            break;
        case DashboardSection::SystemCenter:
            renderSystemSection(gfx, ctx, contentRect, rtl);
            break;
        case DashboardSection::Settings:
            renderSettingsSection(gfx, ctx, contentRect, rtl);
            break;
        default:
            renderInDevSection(gfx, ctx, contentRect, rtl);
            break;
    }
    gfx.clearScissor();

    renderBottomBar(gfx, ctx, safe, rtl);

    if (m_section == DashboardSection::Store && m_storeDetailOpen) {
        renderStoreDetailModal(gfx, ctx, safe, rtl);
    } else if (m_section == DashboardSection::FreePlay && m_freePlayDetailOpen) {
        renderFreePlayDetailModal(gfx, ctx, safe, rtl);
    } else if (m_section == DashboardSection::PkgCenter &&
               ctx.pkgCenter.operationStatus().phase != PkgInstallPhase::Idle) {
        renderPkgOperationModal(gfx, ctx, safe, rtl);
    }

    if (m_contextOpen) {
        renderContextMenu(gfx, ctx, safe, rtl);
    }
}

void DashboardModule::renderTopBar(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                 const Rect& safe, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const i32 h = hd1080 ? 74 : 54;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    const Rect bar{safe.x, safe.y, safe.w, h};
    gfx.drawRoundedPanel(bar, 12, panelBg, border, false);

    // Logo + Brand title
    const i32 logoSize = hd1080 ? 46 : 34;
    const i32 logoX = rtl ? (bar.x + bar.w - logoSize - 16) : (bar.x + 16);
    ctx.ui.drawNexusLogo(gfx, Rect{logoX, bar.y + (h - logoSize) / 2, logoSize, logoSize}, th);

    const i32 titleW = hd1080 ? 440 : 300;
    const i32 titleX = rtl ? (logoX - titleW - 14) : (logoX + logoSize + 14);
    ctx.font.drawString(gfx, Rect{titleX, bar.y + 6, titleW, h / 2},
                        FontSize::Heading, pri, "NEXUS", rtl);
    ctx.font.drawString(gfx, Rect{titleX, bar.y + h / 2 - 2, titleW, h / 2 - 4},
                        FontSize::Small, textMut, ctx.localization.get("app.subtitle"), rtl);

    // Right-side (or Left-side in RTL) live telemetry pills: Clock, Network, Storage, User
    const SystemInfoSnapshot& sys = ctx.systemCenter.snapshot();
    const std::string clockStr = formatCurrentClock();
    const std::string netStr = ctx.localization.get(ctx.network.statusLocKey());
    const std::string hddStr = sys.hddKnown ? sys.hddSummary : "Storage N/A";
    const std::string userStr = ctx.localization.get("top.user_placeholder");

    const std::string statusLine = userStr + "  |  " + hddStr + "  |  " + netStr + "  |  " + clockStr;
    const i32 statusW = safe.w - titleW - logoSize - 80;
    const i32 statusX = rtl ? (bar.x + 16) : (bar.x + bar.w - statusW - 16);
    if (statusW > 180) {
        ctx.font.drawString(gfx, Rect{statusX, bar.y, statusW, h},
                            FontSize::Small, textPri, statusLine, rtl,
                            rtl ? TextAlign::Left : TextAlign::Right);
    }
}

void DashboardModule::renderLeftRail(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                   const Rect& railRect, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color activeBg = mixPanelColor(th.panelActiveBg, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    gfx.drawRoundedPanel(railRect, 12, panelBg, border, false);

    const i32 pad = 10;
    const i32 gap = hd1080 ? 8 : 5;
    const i32 itemH = (railRect.h - 2 * pad - static_cast<i32>(kSectionCount - 1) * gap) /
                      static_cast<i32>(kSectionCount);
    const i32 iconSize = hd1080 ? 22 : 16;

    for (std::size_t i = 0; i < kSectionCount; ++i) {
        const DashboardSection sec = static_cast<DashboardSection>(i);
        const bool isActive = (sec == m_section);
        const bool focused = isActive && (m_focusZone == FocusZone::Rail);
        const Rect itemRect{railRect.x + pad, railRect.y + pad + static_cast<i32>(i) * (itemH + gap),
                            railRect.w - 2 * pad, itemH};

        Color glow = pri;
        glow.a = ctx.ui.animatedFocusAlpha(150);
        gfx.drawRoundedPanel(itemRect, 8,
                             isActive ? activeBg : Color{10, 14, 28, 120},
                             focused ? pri : (isActive ? th.secondary : Color{36, 48, 82, 120}),
                             focused, glow);

        const i32 iconX = rtl ? (itemRect.x + itemRect.w - iconSize - 12) : (itemRect.x + 12);
        const Color labelCol = isActive ? textPri : textMut;
        ctx.ui.drawIcon(gfx, Rect{iconX, itemRect.y + (itemH - iconSize) / 2, iconSize, iconSize},
                        sectionIcon(sec), isActive ? pri : textMut);

        const i32 labelW = itemRect.w - iconSize - 34;
        const i32 labelX = rtl ? (itemRect.x + 10) : (iconX + iconSize + 10);
        ctx.font.drawString(gfx, Rect{labelX, itemRect.y, labelW, itemH},
                            FontSize::Body, labelCol, ctx.localization.get(sectionLocKey(sec)), rtl);
    }
}

void DashboardModule::renderHomeSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                        const Rect& body, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color activeBg = mixPanelColor(th.panelActiveBg, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    // 1. Featured Game / Onboarding Hero Card
    const i32 heroH = (body.h * 34) / 100;
    const Rect hero{body.x, body.y, body.w, heroH};
    gfx.drawRoundedPanel(hero, 14, panelBg, sec, false);

    const std::vector<std::size_t> allGames = ctx.library.queryIndices(
        LibraryFilterMode::All, GameRegion::All, "", LibrarySortMode::Alphabetical);

    if (!allGames.empty()) {
        const LibraryGame& feat = ctx.library.games()[allGames[0]];
        const ImageData& cover = ctx.textures.getOrQueueCover(
            feat.titleId, feat.coverPath, feat.titleId.c_str(), pri, sec);
        const i32 covSize = heroH - 32;
        const i32 covX = rtl ? (hero.x + hero.w - covSize - 20) : (hero.x + 20);
        gfx.blitArgbImage(Rect{covX, hero.y + 16, covSize, covSize},
                          cover.pixels.data(), cover.width, cover.height, 255);
        gfx.drawRoundedOutline(Rect{covX, hero.y + 16, covSize, covSize}, 8, 2, pri);

        const i32 textW = hero.w - covSize - 64;
        const i32 textX = rtl ? (hero.x + 20) : (covX + covSize + 22);
        ctx.font.drawString(gfx, Rect{textX, hero.y + 18, textW, 28},
                            FontSize::Small, pri, ctx.localization.get("home.featured"), rtl);
        ctx.font.drawString(gfx, Rect{textX, hero.y + 52, textW, 40},
                            FontSize::Display, textPri, feat.title, rtl);
        const std::string meta = feat.titleId + "  ·  " +
                                 GameLibrary::regionName(feat.region) + "  ·  " +
                                 GameLibrary::formatSizeHuman(feat.sizeBytes) + "  ·  " +
                                 feat.locationLabel;
        ctx.font.drawString(gfx, Rect{textX, hero.y + 104, textW, 30},
                            FontSize::Body, textMut, meta, rtl);
    } else {
        ctx.font.drawString(gfx, Rect{hero.x + 24, hero.y + 22, hero.w - 48, 32},
                            FontSize::Small, pri, ctx.localization.get("home.featured"), rtl);
        ctx.font.drawString(gfx, Rect{hero.x + 24, hero.y + 60, hero.w - 48, 44},
                            FontSize::Heading, textPri, ctx.localization.get("home.no_games_title"), rtl);
        ctx.font.drawString(gfx, Rect{hero.x + 24, hero.y + 112, hero.w - 48, 34},
                            FontSize::Body, textMut, ctx.localization.get("home.no_games_desc"), rtl);
    }

    // 2. Quick Actions Row (4 focusable tiles)
    const i32 gap = hd1080 ? 14 : 10;
    const i32 qaY = hero.y + heroH + gap;
    const i32 qaH = hd1080 ? 92 : 66;
    const i32 qaW = (body.w - 3 * gap) / 4;
    const char* qaKeys[4] = {
        "home.action_scan",
        "home.action_system",
        "home.action_theme",
        "home.action_lang"
    };
    const IconId qaIcons[4] = {
        IconId::Library, IconId::System, IconId::Settings, IconId::Network
    };

    for (std::size_t i = 0; i < 4; ++i) {
        const std::size_t visIdx = rtl ? (3 - i) : i;
        const Rect qaRect{body.x + static_cast<i32>(visIdx) * (qaW + gap), qaY, qaW, qaH};
        const bool focused = (m_focusZone == FocusZone::Content) && (m_homeActionIndex == i);
        Color glow = pri;
        glow.a = ctx.ui.animatedFocusAlpha(140);
        gfx.drawRoundedPanel(qaRect, 10, focused ? activeBg : panelBg,
                             focused ? pri : border, focused, glow);
        const i32 iSz = hd1080 ? 24 : 18;
        const i32 qaIconX = rtl ? (qaRect.x + qaRect.w - iSz - 14) : (qaRect.x + 14);
        const i32 qaTxtX = rtl ? (qaRect.x + 12) : (qaRect.x + iSz + 24);
        ctx.ui.drawIcon(gfx, Rect{qaIconX, qaRect.y + (qaH - iSz) / 2, iSz, iSz},
                        qaIcons[i], focused ? pri : textMut);
        ctx.font.drawString(gfx, Rect{qaTxtX, qaRect.y, qaRect.w - iSz - 36, qaH},
                            FontSize::Body, focused ? textPri : textMut,
                            ctx.localization.get(qaKeys[i]), rtl);
    }

    // 3. Lower Grid: Recent/Favorites summary + Live System Status Cards
    const i32 lowY = qaY + qaH + gap;
    const i32 lowH = body.y + body.h - lowY;
    const i32 halfW = (body.w - gap) / 2;

    const Rect libSummary{rtl ? (body.x + halfW + gap) : body.x, lowY, halfW, lowH};
    const Rect sysSummary{rtl ? body.x : (body.x + halfW + gap), lowY, halfW, lowH};

    gfx.drawRoundedPanel(libSummary, 12, panelBg, border, false);
    ctx.font.drawString(gfx, Rect{libSummary.x + 18, libSummary.y + 14, libSummary.w - 36, 30},
                        FontSize::Heading, pri, ctx.localization.get("home.library_summary"), rtl);

    const std::vector<std::size_t> favs = ctx.library.queryIndices(
        LibraryFilterMode::Favorites, GameRegion::All, "", LibrarySortMode::Alphabetical);
    const std::vector<std::size_t> recents = ctx.library.queryIndices(
        LibraryFilterMode::Recent, GameRegion::All, "", LibrarySortMode::Recent);

    char countBuf[96];
    std::snprintf(countBuf, sizeof(countBuf), "%zu Total  |  %zu Favorites  |  %zu Recent",
                  ctx.library.games().size(), favs.size(), recents.size());
    ctx.font.drawString(gfx, Rect{libSummary.x + 18, libSummary.y + 52, libSummary.w - 36, 28},
                        FontSize::Body, textPri, countBuf, rtl);

    if (!recents.empty()) {
        const LibraryGame& rg = ctx.library.games()[recents[0]];
        ctx.font.drawString(gfx, Rect{libSummary.x + 18, libSummary.y + 92, libSummary.w - 36, 28},
                            FontSize::Small, textMut,
                            ctx.localization.get("home.recent_label") + ": " + rg.title, rtl);
    } else {
        ctx.font.drawString(gfx, Rect{libSummary.x + 18, libSummary.y + 92, libSummary.w - 36, 28},
                            FontSize::Small, textMut,
                            ctx.localization.get("home.no_recent"), rtl);
    }

    // System status card
    const SystemInfoSnapshot& sys = ctx.systemCenter.snapshot();
    gfx.drawRoundedPanel(sysSummary, 12, panelBg, border, false);
    ctx.font.drawString(gfx, Rect{sysSummary.x + 18, sysSummary.y + 14, sysSummary.w - 36, 30},
                        FontSize::Heading, sec, ctx.localization.get("home.system_status"), rtl);
    ctx.font.drawString(gfx, Rect{sysSummary.x + 18, sysSummary.y + 52, sysSummary.w - 36, 28},
                        FontSize::Body, textPri,
                        sys.compatEnvironment + " (" +
                            ctx.localization.get(SystemCenter::confidenceLocKey(sys.compatConfidence)) + ")",
                        rtl);
    ctx.font.drawString(gfx, Rect{sysSummary.x + 18, sysSummary.y + 88, sysSummary.w - 36, 28},
                        FontSize::Small, textMut,
                        sys.displaySummary + "  |  " + sys.hddSummary, rtl);
    ctx.font.drawString(gfx, Rect{sysSummary.x + 18, sysSummary.y + 122, sysSummary.w - 36, 28},
                        FontSize::Small, pri,
                        ctx.localization.get("settings.theme_preset") + ": " +
                            ctx.localization.get(ThemeEngine::presetLocKey(th.preset)),
                        rtl);
}

void DashboardModule::renderStoreSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                         const Rect& body, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color activeBg = mixPanelColor(th.panelActiveBg, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    // Store Toolbar: Category [L2] | Search [Sel] | Refresh [R2] | Sync & Network status
    const i32 toolH = hd1080 ? 54 : 42;
    const Rect toolbar{body.x, body.y, body.w, toolH};
    gfx.drawRoundedPanel(toolbar, 10, panelBg, border, false);

    const std::string toolLine = std::string("[L2] ") +
                                 ctx.localization.get(StoreModule::categoryFilterLocKey(m_storeCategory)) +
                                 "  |  [Sel] " + (m_storeSearchQuery.empty() ? "All" : m_storeSearchQuery) +
                                 "  |  [R2] " + ctx.localization.get("store.action_refresh") +
                                 "  |  " + ctx.localization.get(StoreModule::syncStateLocKey(ctx.store.syncState()));
    ctx.font.drawString(gfx, Rect{toolbar.x + 16, toolbar.y, toolbar.w - 32, toolH},
                        FontSize::Small, pri, toolLine, rtl);

    const i32 gap = hd1080 ? 14 : 10;
    const i32 featH = hd1080 ? 150 : 106;
    const Rect featRect{body.x, toolbar.y + toolH + gap, body.w, featH};
    gfx.drawRoundedPanel(featRect, 12, panelBg, sec, false);

    if (!ctx.store.items().empty()) {
        const StoreCatalogItem& feat = ctx.store.items()[ctx.store.featuredItemIndex()];
        const i32 covSz = featH - 24;
        const i32 covX = rtl ? (featRect.x + featRect.w - covSz - 16) : (featRect.x + 16);
        const ImageData& cov = ctx.textures.getOrQueueCover(
            feat.id, feat.artworkPath, feat.id.c_str(), pri, sec);
        gfx.blitArgbImage(Rect{covX, featRect.y + 12, covSz, covSz},
                          cov.pixels.data(), cov.width, cov.height, 255);
        gfx.drawRoundedOutline(Rect{covX, featRect.y + 12, covSz, covSz}, 8, 2, pri);

        const i32 txW = featRect.w - covSz - 52;
        const i32 txX = rtl ? (featRect.x + 16) : (covX + covSz + 18);
        ctx.font.drawString(gfx, Rect{txX, featRect.y + 10, txW, 24},
                            FontSize::Small, pri,
                            ctx.localization.get("store.featured") + "  " + StoreModule::originBadgeText(feat.origin),
                            rtl);
        ctx.font.drawString(gfx, Rect{txX, featRect.y + 38, txW, 34},
                            FontSize::Heading, textPri, feat.title, rtl);
        const std::string meta = feat.category + "  |  v" + feat.version + "  |  " +
                                 GameLibrary::formatSizeHuman(feat.sizeBytes) + "  |  " +
                                 ctx.localization.get(StoreModule::availabilityLocKey(feat.availability));
        ctx.font.drawString(gfx, Rect{txX, featRect.y + 76, txW, 24},
                            FontSize::Small, textMut, meta, rtl);
    }

    const std::vector<std::size_t> items = ctx.store.queryIndices(m_storeCategory, m_storeSearchQuery);
    const i32 gridY = featRect.y + featH + gap;
    const i32 gridH = body.y + body.h - gridY;

    if (items.empty()) {
        const Rect emptyBox{body.x, gridY, body.w, gridH};
        gfx.drawRoundedPanel(emptyBox, 12, panelBg, border, m_focusZone == FocusZone::Content);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 24, emptyBox.y + 30, emptyBox.w - 48, 34},
                            FontSize::Heading, textPri, ctx.localization.get("store.empty_title"), rtl);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 24, emptyBox.y + 74, emptyBox.w - 48, 30},
                            FontSize::Body, textMut, ctx.localization.get("store.empty_desc"), rtl);
        return;
    }

    constexpr std::size_t kCols = 3;
    const i32 cardW = (body.w - static_cast<i32>(kCols - 1) * gap) / static_cast<i32>(kCols);
    const i32 cardH = (gridH - gap) / 2;
    const std::size_t selRow = m_storeSelectedIndex / kCols;
    const std::size_t startRow = selRow >= 2 ? (selRow - 1) : 0;

    for (std::size_t row = 0; row < 2; ++row) {
        for (std::size_t col = 0; col < kCols; ++col) {
            const std::size_t idxPos = (startRow + row) * kCols + col;
            if (idxPos >= items.size()) break;
            const StoreCatalogItem& it = ctx.store.items()[items[idxPos]];
            const std::size_t visCol = rtl ? (kCols - 1 - col) : col;
            const Rect card{
                body.x + static_cast<i32>(visCol) * (cardW + gap),
                gridY + static_cast<i32>(row) * (cardH + gap),
                cardW,
                cardH
            };
            const bool focused = (m_focusZone == FocusZone::Content) && (idxPos == m_storeSelectedIndex);
            Color glow = pri;
            glow.a = ctx.ui.animatedFocusAlpha(150);
            gfx.drawRoundedPanel(card, 12, focused ? activeBg : panelBg,
                                 focused ? pri : border, focused, glow);

            const i32 covSz = hd1080 ? 72 : 48;
            const i32 covX = rtl ? (card.x + card.w - covSz - 12) : (card.x + 12);
            const ImageData& cov = ctx.textures.getOrQueueCover(
                it.id, it.artworkPath, it.id.c_str(), pri, sec);
            gfx.blitArgbImage(Rect{covX, card.y + 12, covSz, covSz},
                              cov.pixels.data(), cov.width, cov.height, 255);
            gfx.drawRoundedOutline(Rect{covX, card.y + 12, covSz, covSz}, 6, 1, focused ? pri : border);

            const i32 txtW = card.w - covSz - 36;
            const i32 txtX = rtl ? (card.x + 12) : (covX + covSz + 12);
            ctx.font.drawString(gfx, Rect{txtX, card.y + 10, txtW, 28},
                                FontSize::Body, textPri, it.title, rtl);
            ctx.font.drawString(gfx, Rect{txtX, card.y + 40, txtW, 22},
                                FontSize::Small, pri,
                                StoreModule::originBadgeText(it.origin) + "  " + it.category + "  v" + it.version,
                                rtl);
            const std::string foot = GameLibrary::formatSizeHuman(it.sizeBytes) + "  |  " +
                                     ctx.localization.get(StoreModule::availabilityLocKey(it.availability));
            ctx.font.drawString(gfx, Rect{card.x + 12, card.y + cardH - 30, card.w - 24, 22},
                                FontSize::Small, textMut, foot, rtl);
        }
    }
}

void DashboardModule::renderStoreDetailModal(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                             const Rect& safe, bool rtl) noexcept {
    const std::vector<std::size_t> items = ctx.store.queryIndices(m_storeCategory, m_storeSearchQuery);
    if (items.empty() || m_storeSelectedIndex >= items.size()) return;
    const StoreCatalogItem& it = ctx.store.items()[items[m_storeSelectedIndex]];

    const ThemeConfig& th = ctx.theme.config();
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    const i32 w = gfx.display().is1080p ? 920 : 720;
    const i32 h = gfx.display().is1080p ? 540 : 410;
    const Rect modal{safe.x + (safe.w - w) / 2, safe.y + (safe.h - h) / 2, w, h};
    gfx.drawRoundedPanel(modal, 14, Color{8, 12, 24, 248}, pri, true, pri);

    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 18, modal.w - 48, 34},
                        FontSize::Heading, pri,
                        ctx.localization.get("store.detail_title") + "  " + StoreModule::originBadgeText(it.origin),
                        rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 58, modal.w - 48, 36},
                        FontSize::Display, textPri, it.title, rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 102, modal.w - 48, 28},
                        FontSize::Body, sec, it.subtitle, rtl);

    const std::string info1 = ctx.localization.get("store.version") + ": " + it.version +
                              "  |  " + GameLibrary::formatSizeHuman(it.sizeBytes) +
                              "  |  " + ctx.localization.get(StoreModule::contentTypeLocKey(it.contentType));
    const std::string info2 = ctx.localization.get("store.compat") + ": " + it.compatibility;
    const std::string info3 = ctx.localization.get("store.source") + ": " + it.sourceAttribution +
                              "  (" + it.license + ")";
    const std::string info4 = ctx.localization.get("store.install_req") + ": " +
                              ctx.localization.get(StoreModule::installReqLocKey(it.installRequirement));

    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 144, modal.w - 48, 26}, FontSize::Small, textPri, info1, rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 176, modal.w - 48, 26}, FontSize::Small, textMut, info2, rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 208, modal.w - 48, 26}, FontSize::Small, textMut, info3, rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 240, modal.w - 48, 26}, FontSize::Small, pri, info4, rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 280, modal.w - 48, 60}, FontSize::Small, textMut, it.description, rtl);

    const Rect btn{modal.x + 24, modal.y + modal.h - 68, modal.w - 48, 46};
    const bool canQueue = it.hasDownloadDelivery();
    gfx.drawRoundedPanel(btn, 10, canQueue ? Color{14, 34, 62, 230} : Color{22, 24, 36, 220},
                         canQueue ? pri : sec, canQueue, pri);
    const std::string btnText = canQueue
                                    ? ("[X] " + ctx.localization.get("store.action_queue"))
                                    : ctx.localization.get("store.action_demo_notice");
    ctx.font.drawString(gfx, Rect{btn.x + 16, btn.y, btn.w - 32, btn.h},
                        FontSize::Body, canQueue ? textPri : textMut, btnText, rtl);
}

void DashboardModule::renderFreePlaySection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                            const Rect& body, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color activeBg = mixPanelColor(th.panelActiveBg, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    const i32 toolH = hd1080 ? 54 : 42;
    const Rect toolbar{body.x, body.y, body.w, toolH};
    gfx.drawRoundedPanel(toolbar, 10, panelBg, border, false);

    const std::string toolLine = std::string("[L2] ") +
                                 ctx.localization.get(FreePlayModule::filterLocKey(m_freePlayCategory)) +
                                 "  |  [Sel] " + (m_freePlaySearchQuery.empty() ? "All" : m_freePlaySearchQuery) +
                                 "  |  [X] " + ctx.localization.get("free_play.action_details");
    ctx.font.drawString(gfx, Rect{toolbar.x + 16, toolbar.y, toolbar.w - 32, toolH},
                        FontSize::Small, pri, toolLine, rtl);

    const std::vector<std::size_t> items = ctx.freePlay.queryIndices(m_freePlayCategory, m_freePlaySearchQuery);
    const i32 gap = hd1080 ? 14 : 10;
    const i32 gridY = toolbar.y + toolH + gap;
    const i32 gridH = body.y + body.h - gridY;

    if (items.empty()) {
        const Rect emptyBox{body.x, gridY, body.w, gridH};
        gfx.drawRoundedPanel(emptyBox, 12, panelBg, border, m_focusZone == FocusZone::Content);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 24, emptyBox.y + 34, emptyBox.w - 48, 36},
                            FontSize::Heading, textPri, ctx.localization.get("free_play.empty_title"), rtl);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 24, emptyBox.y + 80, emptyBox.w - 48, 30},
                            FontSize::Body, textMut, ctx.localization.get("free_play.empty_desc"), rtl);
        return;
    }

    constexpr std::size_t kCols = 3;
    const i32 cardW = (body.w - static_cast<i32>(kCols - 1) * gap) / static_cast<i32>(kCols);
    const i32 cardH = (gridH - gap) / 2;
    const std::size_t selRow = m_freePlaySelectedIndex / kCols;
    const std::size_t startRow = selRow >= 2 ? (selRow - 1) : 0;

    for (std::size_t row = 0; row < 2; ++row) {
        for (std::size_t col = 0; col < kCols; ++col) {
            const std::size_t idxPos = (startRow + row) * kCols + col;
            if (idxPos >= items.size()) break;
            const FreePlayEntry& e = ctx.freePlay.entries()[items[idxPos]];
            const std::size_t visCol = rtl ? (kCols - 1 - col) : col;
            const Rect card{
                body.x + static_cast<i32>(visCol) * (cardW + gap),
                gridY + static_cast<i32>(row) * (cardH + gap),
                cardW,
                cardH
            };
            const bool focused = (m_focusZone == FocusZone::Content) && (idxPos == m_freePlaySelectedIndex);
            Color glow = pri;
            glow.a = ctx.ui.animatedFocusAlpha(150);
            gfx.drawRoundedPanel(card, 12, focused ? activeBg : panelBg,
                                 focused ? pri : border, focused, glow);

            const i32 covSz = hd1080 ? 72 : 48;
            const i32 covX = rtl ? (card.x + card.w - covSz - 12) : (card.x + 12);
            const ImageData& cov = ctx.textures.getOrQueueCover(
                e.id, e.artworkPath, e.id.c_str(), pri, sec);
            gfx.blitArgbImage(Rect{covX, card.y + 12, covSz, covSz},
                              cov.pixels.data(), cov.width, cov.height, 255);
            gfx.drawRoundedOutline(Rect{covX, card.y + 12, covSz, covSz}, 6, 1, focused ? pri : border);

            const i32 txtW = card.w - covSz - 36;
            const i32 txtX = rtl ? (card.x + 12) : (covX + covSz + 12);
            ctx.font.drawString(gfx, Rect{txtX, card.y + 12, txtW, 28},
                                FontSize::Body, textPri, e.title, rtl);
            ctx.font.drawString(gfx, Rect{txtX, card.y + 44, txtW, 24},
                                FontSize::Small, sec,
                                ctx.localization.get(FreePlayModule::categoryLocKey(e.category)), rtl);

            const Color execCol = (e.executionMethod == ExecutionMethod::NotCurrentlySupported)
                                      ? Color{255, 110, 120, 255}
                                      : (e.isLaunchable() ? pri : textMut);
            ctx.font.drawString(gfx, Rect{card.x + 12, card.y + cardH - 36, card.w - 24, 24},
                                FontSize::Small, execCol,
                                ctx.localization.get(FreePlayModule::executionMethodLocKey(e.executionMethod)),
                                rtl);
        }
    }
}

void DashboardModule::renderFreePlayDetailModal(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                                const Rect& safe, bool rtl) noexcept {
    const std::vector<std::size_t> items = ctx.freePlay.queryIndices(m_freePlayCategory, m_freePlaySearchQuery);
    if (items.empty() || m_freePlaySelectedIndex >= items.size()) return;
    const FreePlayEntry& e = ctx.freePlay.entries()[items[m_freePlaySelectedIndex]];

    const ThemeConfig& th = ctx.theme.config();
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    const i32 w = gfx.display().is1080p ? 860 : 680;
    const i32 h = gfx.display().is1080p ? 460 : 360;
    const Rect modal{safe.x + (safe.w - w) / 2, safe.y + (safe.h - h) / 2, w, h};
    gfx.drawRoundedPanel(modal, 14, Color{8, 12, 24, 248}, sec, true, sec);

    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 18, modal.w - 48, 30},
                        FontSize::Small, sec,
                        ctx.localization.get(FreePlayModule::categoryLocKey(e.category)) + "  [" + e.license + "]",
                        rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 52, modal.w - 48, 38},
                        FontSize::Display, textPri, e.title, rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 98, modal.w - 48, 28},
                        FontSize::Body, pri,
                        ctx.localization.get(FreePlayModule::executionMethodLocKey(e.executionMethod)),
                        rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 142, modal.w - 48, 80},
                        FontSize::Body, textMut, e.supportNotice, rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + modal.h - 54, modal.w - 48, 28},
                        FontSize::Small, textPri,
                        "[O] " + ctx.localization.get("controls.circle"), rtl);
}

void DashboardModule::renderLibrarySection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                           const Rect& body, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color activeBg = mixPanelColor(th.panelActiveBg, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    // Filter / Sort Toolbar
    const i32 toolH = hd1080 ? 58 : 44;
    const Rect toolbar{body.x, body.y, body.w, toolH};
    gfx.drawRoundedPanel(toolbar, 10, panelBg, border, false);

    const char* filterStr = (m_libFilter == LibraryFilterMode::Favorites) ? "Favorites"
                          : (m_libFilter == LibraryFilterMode::Recent)    ? "Recent"
                                                                          : "All";
    const char* sortStr = (m_libSort == LibrarySortMode::Recent)   ? "Recent"
                        : (m_libSort == LibrarySortMode::SizeDesc) ? "Size"
                                                                   : "A-Z";
    std::string statusTxt = std::string("[L2] ") + filterStr +
                            "  |  [Start] " + GameLibrary::regionName(m_libRegion) +
                            "  |  [R2] " + sortStr +
                            "  |  [Sel] " + (m_libSearchQuery.empty() ? "All" : m_libSearchQuery);
    if (ctx.library.isScanning()) {
        char scanBuf[48];
        std::snprintf(scanBuf, sizeof(scanBuf), "  |  Scanning %zu/%zu",
                      ctx.library.scanProcessed(), ctx.library.scanTotal());
        statusTxt += scanBuf;
    }
    ctx.font.drawString(gfx, Rect{toolbar.x + 16, toolbar.y, toolbar.w - 32, toolH},
                        FontSize::Small, pri, statusTxt, rtl);

    const std::vector<std::size_t> items = ctx.library.queryIndices(
        m_libFilter, m_libRegion, m_libSearchQuery, m_libSort);

    const i32 gridY = toolbar.y + toolH + 14;
    const i32 gridH = body.y + body.h - gridY;

    if (items.empty()) {
        const Rect emptyBox{body.x, gridY, body.w, gridH};
        gfx.drawRoundedPanel(emptyBox, 14, panelBg, border, m_focusZone == FocusZone::Content);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 28, emptyBox.y + 42, emptyBox.w - 56, 38},
                            FontSize::Heading, textPri, ctx.localization.get("library.empty_title"), rtl);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 28, emptyBox.y + 92, emptyBox.w - 56, 34},
                            FontSize::Body, textMut, ctx.localization.get("library.empty_desc"), rtl);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 28, emptyBox.y + 142, emptyBox.w - 56, 32},
                            FontSize::Small, pri,
                            "/dev_hdd0/GAMES  |  /dev_hdd0/PS3ISO  |  /dev_usb000/GAMES", rtl);
        return;
    }

    constexpr std::size_t kCols = 3;
    const i32 gap = hd1080 ? 16 : 12;
    const i32 cardW = (body.w - static_cast<i32>(kCols - 1) * gap) / static_cast<i32>(kCols);
    const i32 cardH = (gridH - gap) / 2;
    const std::size_t selectedRow = m_librarySelectedIndex / kCols;
    if (selectedRow < m_libraryScrollRow) m_libraryScrollRow = selectedRow;
    if (selectedRow >= m_libraryScrollRow + 2) m_libraryScrollRow = selectedRow - 1;

    for (std::size_t row = 0; row < 2; ++row) {
        for (std::size_t col = 0; col < kCols; ++col) {
            const std::size_t itemPos = (m_libraryScrollRow + row) * kCols + col;
            if (itemPos >= items.size()) break;
            const LibraryGame& g = ctx.library.games()[items[itemPos]];
            const std::size_t visCol = rtl ? (kCols - 1 - col) : col;
            const Rect card{
                body.x + static_cast<i32>(visCol) * (cardW + gap),
                gridY + static_cast<i32>(row) * (cardH + gap),
                cardW,
                cardH
            };
            const bool focused = (m_focusZone == FocusZone::Content) && (itemPos == m_librarySelectedIndex);
            Color glow = pri;
            glow.a = ctx.ui.animatedFocusAlpha(155);
            gfx.drawRoundedPanel(card, 12, focused ? activeBg : panelBg,
                                 focused ? pri : border, focused, glow);

            const i32 covSize = hd1080 ? 88 : 60;
            const i32 covX = rtl ? (card.x + card.w - covSize - 14) : (card.x + 14);
            const ImageData& cov = ctx.textures.getOrQueueCover(
                g.titleId, g.coverPath, g.titleId.c_str(), pri, sec);
            gfx.blitArgbImage(Rect{covX, card.y + 14, covSize, covSize},
                              cov.pixels.data(), cov.width, cov.height, 255);
            gfx.drawRoundedOutline(Rect{covX, card.y + 14, covSize, covSize}, 6, 1,
                                   focused ? pri : border);

            const i32 txtW = card.w - covSize - 40;
            const i32 txtX = rtl ? (card.x + 14) : (covX + covSize + 14);
            ctx.font.drawString(gfx, Rect{txtX, card.y + 14, txtW, 30},
                                FontSize::Body, textPri, g.title, rtl);
            ctx.font.drawString(gfx, Rect{txtX, card.y + 48, txtW, 24},
                                FontSize::Small, pri,
                                g.titleId + "  ·  " + GameLibrary::regionName(g.region), rtl);

            const std::string foot = GameLibrary::formatSizeHuman(g.sizeBytes) + "  ·  " +
                                     g.locationLabel;
            const i32 favSize = hd1080 ? 18 : 14;
            const i32 footW = g.favorite ? (card.w - favSize - 34) : (card.w - 28);
            const i32 footX = (rtl && g.favorite) ? (card.x + favSize + 20) : (card.x + 14);
            ctx.font.drawString(gfx, Rect{footX, card.y + cardH - 36, footW, 24},
                                FontSize::Small, textMut, foot, rtl);
            if (g.favorite) {
                const i32 favX = rtl ? (card.x + 14) : (card.x + card.w - favSize - 14);
                ctx.ui.drawIcon(gfx, Rect{favX, card.y + cardH - 33, favSize, favSize},
                                IconId::Star, pri);
            }
        }
    }
}

void DashboardModule::renderPkgCenterSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                              const Rect& body, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color activeBg = mixPanelColor(th.panelActiveBg, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    const i32 toolH = hd1080 ? 54 : 42;
    const Rect toolbar{body.x, body.y, body.w, toolH};
    gfx.drawRoundedPanel(toolbar, 10, panelBg, border, false);

    const i32 gap = hd1080 ? 12 : 8;
    const i32 mainY = toolbar.y + toolH + gap;
    const i32 mainH = body.y + body.h - mainY;

    if (m_pkgView == PkgCenterView::History) {
        const std::string hBar = ctx.localization.get("pkg_center.history_title") +
                                 "  |  [O] " + ctx.localization.get("controls.circle");
        ctx.font.drawString(gfx, Rect{toolbar.x + 16, toolbar.y, toolbar.w - 32, toolH},
                            FontSize::Small, sec, hBar, rtl);

        const auto& hist = ctx.pkgCenter.history();
        if (hist.empty()) {
            const Rect emptyBox{body.x, mainY, body.w, mainH};
            gfx.drawRoundedPanel(emptyBox, 12, panelBg, border, m_focusZone == FocusZone::Content);
            ctx.font.drawString(gfx, Rect{emptyBox.x + 24, emptyBox.y + 34, emptyBox.w - 48, 36},
                                FontSize::Heading, textPri, ctx.localization.get("pkg_center.history_empty"), rtl);
            return;
        }

        const i32 rowH = hd1080 ? 74 : 56;
        const std::size_t maxRows = static_cast<std::size_t>(std::max(1, mainH / (rowH + 6)));
        for (std::size_t r = 0; r < maxRows; ++r) {
            const std::size_t idx = m_pkgHistoryScroll + r;
            if (idx >= hist.size()) break;
            const PkgInstallHistoryEntry& e = hist[idx];
            const Rect row{body.x, mainY + static_cast<i32>(r) * (rowH + 6), body.w, rowH};
            gfx.drawRoundedPanel(row, 8, panelBg, border, r == 0);
            const std::string topLine = e.fileName + "  (" +
                                        (e.titleId.empty() ? std::string("N/A") : e.titleId) +
                                        ")  [" + ctx.localization.get(PkgCenterModule::phaseLocKey(e.outcome)) + "]";
            ctx.font.drawString(gfx, Rect{row.x + 16, row.y + 6, row.w - 32, rowH / 2 - 4},
                                FontSize::Body, textPri, topLine, rtl);
            ctx.font.drawString(gfx, Rect{row.x + 16, row.y + rowH / 2, row.w - 32, rowH / 2 - 6},
                                FontSize::Small, textMut, e.detail, rtl);
        }
        return;
    }

    const std::vector<std::size_t> items = ctx.pkgCenter.queryIndices(
        m_pkgFilter, m_pkgSort, m_pkgSearchQuery);

    if (m_pkgView == PkgCenterView::Details && !items.empty()) {
        const std::size_t clampedIdx = (m_pkgSelectedIndex < items.size()) ? m_pkgSelectedIndex : (items.size() - 1);
        const PkgInfo& p = ctx.pkgCenter.packages()[items[clampedIdx]];
        const PkgEnvironmentAssessment env = PkgCenterModule::validateForEnvironment(p, ctx.compat);

        const std::string dBar = ctx.localization.get("pkg_center.detail_title") +
                                 "  |  [X] " + ctx.localization.get("pkg_center.action_stage") +
                                 "  |  [R2] " + ctx.localization.get("pkg_center.action_hash") +
                                 "  |  [O] " + ctx.localization.get("controls.circle");
        ctx.font.drawString(gfx, Rect{toolbar.x + 16, toolbar.y, toolbar.w - 32, toolH},
                            FontSize::Small, pri, dBar, rtl);

        const Rect card{body.x, mainY, body.w, mainH};
        gfx.drawRoundedPanel(card, 14, panelBg, p.isStructurallyValid() ? pri : Color{244, 63, 94, 255}, true, pri);

        const i32 lineH = hd1080 ? 34 : 26;
        i32 cy = card.y + 18;
        ctx.font.drawString(gfx, Rect{card.x + 22, cy, card.w - 44, lineH},
                            FontSize::Heading, textPri, p.fileName, rtl);
        cy += lineH + 6;
        const std::string meta1 = p.sourceLabel + "  |  " + GameLibrary::formatSizeHuman(p.fileSizeBytes) +
                                  "  |  " + PkgParser::revisionLabel(p.revision) +
                                  "  |  " + ctx.localization.get(PkgParser::contentKindLocKey(p.contentKind));
        ctx.font.drawString(gfx, Rect{card.x + 22, cy, card.w - 44, lineH}, FontSize::Body, pri, meta1, rtl);
        cy += lineH;
        const std::string meta2 = "Content ID: " + (p.contentId.empty() ? std::string("Unavailable") : p.contentId) +
                                  "  |  Title ID: " + (p.titleId.empty() ? std::string("N/A") : p.titleId);
        ctx.font.drawString(gfx, Rect{card.x + 22, cy, card.w - 44, lineH}, FontSize::Small, textPri, meta2, rtl);
        cy += lineH;
        const std::string valLine = ctx.localization.get(PkgParser::validationLocKey(p.validationStatus)) +
                                    "  |  " + ctx.localization.get("pkg_center.sig_unverified");
        ctx.font.drawString(gfx, Rect{card.x + 22, cy, card.w - 44, lineH},
                            FontSize::Small, p.isStructurallyValid() ? Color{52, 211, 153, 255} : Color{244, 63, 94, 255},
                            valLine, rtl);
        cy += lineH;
        const std::string shaLine = p.sha256Computed
                                        ? ("SHA-256: " + p.sha256Hex)
                                        : ctx.localization.get("pkg_center.sha_not_computed");
        ctx.font.drawString(gfx, Rect{card.x + 22, cy, card.w - 44, lineH}, FontSize::Small, textMut, shaLine, rtl);
        cy += lineH + 4;
        ctx.font.drawString(gfx, Rect{card.x + 22, cy, card.w - 44, lineH}, FontSize::Small, sec, env.summary, rtl);
        cy += lineH;
        ctx.font.drawString(gfx, Rect{card.x + 22, cy, card.w - 44, lineH}, FontSize::Small, textMut, env.guidance, rtl);
        return;
    }

    // Browser view toolbar
    std::string toolLine = std::string("[L2] ") +
                           ctx.localization.get(PkgCenterModule::filterLocKey(m_pkgFilter)) +
                           "  |  [R2] " + ctx.localization.get(PkgCenterModule::sortLocKey(m_pkgSort)) +
                           "  |  [Start] " + ctx.localization.get("pkg_center.action_history") +
                           "  |  [Sel] " + ctx.localization.get("pkg_center.action_rescan");
    if (ctx.pkgCenter.isScanning()) {
        char sBuf[48];
        std::snprintf(sBuf, sizeof(sBuf), "  (%zu/%zu)",
                      ctx.pkgCenter.scanProcessed(), ctx.pkgCenter.scanTotal());
        toolLine += sBuf;
    }
    ctx.font.drawString(gfx, Rect{toolbar.x + 16, toolbar.y, toolbar.w - 32, toolH},
                        FontSize::Small, pri, toolLine, rtl);

    if (items.empty()) {
        const Rect emptyBox{body.x, mainY, body.w, mainH};
        gfx.drawRoundedPanel(emptyBox, 12, panelBg, border, m_focusZone == FocusZone::Content);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 24, emptyBox.y + 34, emptyBox.w - 48, 36},
                            FontSize::Heading, textPri, ctx.localization.get("pkg_center.empty_title"), rtl);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 24, emptyBox.y + 80, emptyBox.w - 48, 34},
                            FontSize::Body, textMut, ctx.localization.get("pkg_center.empty_desc"), rtl);
        ctx.font.drawString(gfx, Rect{emptyBox.x + 24, emptyBox.y + 124, emptyBox.w - 48, 30},
                            FontSize::Small, pri,
                            "/dev_usb000/packages  |  /dev_hdd0/packages  |  USRDIR/downloads", rtl);
        return;
    }

    const i32 rowH = hd1080 ? 84 : 62;
    const i32 rowGap = hd1080 ? 10 : 6;
    const std::size_t visibleRows = static_cast<std::size_t>(std::max(1, mainH / (rowH + rowGap)));
    const std::size_t startRow = (m_pkgSelectedIndex >= visibleRows)
                                     ? (m_pkgSelectedIndex - visibleRows + 1)
                                     : 0;

    for (std::size_t r = 0; r < visibleRows; ++r) {
        const std::size_t pos = startRow + r;
        if (pos >= items.size()) break;
        const PkgInfo& p = ctx.pkgCenter.packages()[items[pos]];
        const bool focused = (m_focusZone == FocusZone::Content) && (pos == m_pkgSelectedIndex);
        const Rect card{body.x, mainY + static_cast<i32>(r) * (rowH + rowGap), body.w, rowH};
        Color glow = pri;
        glow.a = ctx.ui.animatedFocusAlpha(150);
        gfx.drawRoundedPanel(card, 10, focused ? activeBg : panelBg,
                             focused ? pri : border, focused, glow);

        const i32 iconSz = hd1080 ? 36 : 26;
        const i32 iconX = rtl ? (card.x + card.w - iconSz - 16) : (card.x + 16);
        ctx.ui.drawIcon(gfx, Rect{iconX, card.y + (rowH - iconSz) / 2, iconSz, iconSz},
                        IconId::Pkg, p.isStructurallyValid() ? pri : Color{244, 63, 94, 255});

        const i32 txW = card.w - iconSz - 52;
        const i32 txX = rtl ? (card.x + 16) : (iconX + iconSz + 16);
        ctx.font.drawString(gfx, Rect{txX, card.y + 8, txW, rowH / 2 - 4},
                            FontSize::Body, textPri, p.fileName, rtl);
        const std::string sub = p.sourceLabel + "  |  " +
                                (p.contentId.empty() ? std::string("No Content ID") : p.contentId) +
                                "  |  " + GameLibrary::formatSizeHuman(p.fileSizeBytes) +
                                "  |  " + ctx.localization.get(PkgParser::validationLocKey(p.validationStatus));
        ctx.font.drawString(gfx, Rect{txX, card.y + rowH / 2, txW, rowH / 2 - 6},
                            FontSize::Small, focused ? pri : textMut, sub, rtl);
    }
}

void DashboardModule::renderPkgOperationModal(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                              const Rect& safe, bool rtl) noexcept {
    const PkgOperationStatus& op = ctx.pkgCenter.operationStatus();
    if (op.phase == PkgInstallPhase::Idle) return;

    const ThemeConfig& th = ctx.theme.config();
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    const i32 w = gfx.display().is1080p ? 900 : 700;
    const i32 h = gfx.display().is1080p ? 480 : 370;
    const Rect modal{safe.x + (safe.w - w) / 2, safe.y + (safe.h - h) / 2, w, h};
    const Color borderCol = (op.phase == PkgInstallPhase::Failed) ? Color{244, 63, 94, 255} : pri;
    gfx.drawRoundedPanel(modal, 14, Color{8, 12, 24, 248}, borderCol, true, borderCol);

    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 18, modal.w - 48, 32},
                        FontSize::Heading, borderCol,
                        ctx.localization.get(PkgCenterModule::phaseLocKey(op.phase)), rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 56, modal.w - 48, 34},
                        FontSize::Display, textPri, op.fileName, rtl);

    const std::string line1 = ctx.localization.get(PkgCenterModule::modeLocKey(op.mode)) +
                              "  ->  " + op.destinationPath;
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 102, modal.w - 48, 28},
                        FontSize::Small, sec, line1, rtl);
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + 138, modal.w - 48, 56},
                        FontSize::Body, textMut, op.statusMessage, rtl);

    const Rect bar{modal.x + 24, modal.y + 216, modal.w - 48, 24};
    ctx.ui.drawProgressBar(gfx, bar, op.progressPercent(), pri, Color{20, 28, 48, 255}, borderCol);

    const std::string footer = (op.phase == PkgInstallPhase::Confirming)
                                   ? ("[X] " + ctx.localization.get("pkg_center.confirm_yes") +
                                      "   |   [O] " + ctx.localization.get("pkg_center.confirm_no"))
                                   : (op.isBusy()
                                          ? ("[O] " + ctx.localization.get("pkg_center.confirm_no"))
                                          : ("[X / O] " + ctx.localization.get("controls.circle")));
    ctx.font.drawString(gfx, Rect{modal.x + 24, modal.y + modal.h - 54, modal.w - 48, 30},
                        FontSize::Body, textPri, footer, rtl);
}

void DashboardModule::renderSystemSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                          const Rect& body, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    const SystemInfoSnapshot& sys = ctx.systemCenter.snapshot();
    const i32 gap = hd1080 ? 12 : 8;
    const i32 topH = (body.h * 64) / 100;
    const i32 cardW = (body.w - gap) / 2;
    const i32 cardH = (topH - 3 * gap) / 4;

    std::string usbText = "None detected";
    if (!sys.usbDevices.empty()) {
        usbText.clear();
        for (std::size_t i = 0; i < sys.usbDevices.size(); ++i) {
            if (i > 0) usbText += ", ";
            usbText += sys.usbDevices[i];
        }
    }

    const std::pair<const char*, std::string> rows[8] = {
        {"system.model", sys.consoleModel},
        {"system.firmware", sys.firmwareInfo},
        {"system.compat", sys.compatEnvironment + " [" +
                              ctx.localization.get(SystemCenter::confidenceLocKey(sys.compatConfidence)) + "]"},
        {"system.hdd", sys.hddSummary},
        {"system.usb", usbText},
        {"system.display", sys.displaySummary},
        {"system.version", sys.appVersion},
        {"system.temp", sys.temperatureSummary}
    };

    for (int i = 0; i < 8; ++i) {
        const int col = i % 2;
        const int row = i / 2;
        const int visCol = rtl ? (1 - col) : col;
        const Rect card{body.x + visCol * (cardW + gap), body.y + row * (cardH + gap), cardW, cardH};
        gfx.drawRoundedPanel(card, 10, panelBg, (i == 2) ? pri : border, false);
        ctx.font.drawString(gfx, Rect{card.x + 16, card.y + 6, card.w - 32, cardH / 2 - 4},
                            FontSize::Small, (i % 2 == 0) ? pri : sec,
                            ctx.localization.get(rows[i].first), rtl);
        ctx.font.drawString(gfx, Rect{card.x + 16, card.y + cardH / 2 - 2, card.w - 32, cardH / 2 - 4},
                            FontSize::Small, textPri, rows[i].second, rtl);
    }

    // Bottom Capability Matrix Panel (CFW / HEN runtime feature states)
    const i32 matY = body.y + topH + gap;
    const i32 matH = body.y + body.h - matY;
    const Rect matPanel{body.x, matY, body.w, matH};
    gfx.drawRoundedPanel(matPanel, 12, panelBg, sec, false);
    ctx.font.drawString(gfx, Rect{matPanel.x + 16, matPanel.y + 8, matPanel.w - 32, 26},
                        FontSize::Small, sec, ctx.localization.get("compat.matrix_title"), rtl);

    const auto& feats = ctx.compat.featureMatrix();
    const i32 fColW = (matPanel.w - 48) / 2;
    const i32 fRowH = std::max(18, (matH - 42) / 4);
    for (std::size_t i = 0; i < feats.size(); ++i) {
        const std::size_t col = i / 4;
        const std::size_t row = i % 4;
        const std::size_t visCol = rtl ? (1 - col) : col;
        const i32 fx = matPanel.x + 16 + static_cast<i32>(visCol) * (fColW + 16);
        const i32 fy = matPanel.y + 36 + static_cast<i32>(row) * fRowH;
        const std::string line = ctx.localization.get(feats[i].nameLocKey) + ": " +
                                 ctx.localization.get(CompatibilityLayer::availabilityLocKey(feats[i].availability));
        const Color colTxt = (feats[i].availability == FeatureAvailability::Supported)
                                 ? Color{52, 211, 153, 255}
                                 : (feats[i].availability == FeatureAvailability::Unsupported
                                        ? Color{244, 63, 94, 255}
                                        : textMut);
        ctx.font.drawString(gfx, Rect{fx, fy, fColW, fRowH}, FontSize::Small, colTxt, line, rtl);
    }
}

void DashboardModule::renderSettingsSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                            const Rect& body, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color activeBg = mixPanelColor(th.panelActiveBg, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    char animBuf[16], brightBuf[16], dzBuf[16], priBuf[16], secBuf[16];
    std::snprintf(animBuf, sizeof(animBuf), "%u%%", th.animationIntensity);
    std::snprintf(brightBuf, sizeof(brightBuf), "%u%%", th.brightnessPercent);
    std::snprintf(dzBuf, sizeof(dzBuf), "%u", ctx.config.data().analogDeadzone);
    std::snprintf(priBuf, sizeof(priBuf), "#%02X%02X%02X", th.primary.r, th.primary.g, th.primary.b);
    std::snprintf(secBuf, sizeof(secBuf), "#%02X%02X%02X", th.secondary.r, th.secondary.g, th.secondary.b);

    const char* vmode = (ctx.config.data().videoMode == PreferredVideoMode::Mode1080p) ? "1080p"
                      : (ctx.config.data().videoMode == PreferredVideoMode::Mode720p)  ? "720p"
                                                                                       : "Auto";

    const std::pair<std::string, std::string> rows[kSettingsRowCount] = {
        {ctx.localization.get("settings.theme_preset"), ctx.localization.get(ThemeEngine::presetLocKey(th.preset))},
        {ctx.localization.get("settings.primary_color"), priBuf},
        {ctx.localization.get("settings.secondary_color"), secBuf},
        {ctx.localization.get("settings.bg_style"), ctx.localization.get(ThemeEngine::backgroundLocKey(th.backgroundStyle))},
        {ctx.localization.get("settings.anim_intensity"), animBuf},
        {ctx.localization.get("settings.brightness"), brightBuf},
        {ctx.localization.get("settings.ui_sfx"), th.uiSfxEnabled ? "ON" : "OFF"},
        {ctx.localization.get("settings.language"), ctx.localization.isRtl() ? "Arabic (RTL)" : "English (LTR)"},
        {ctx.localization.get("settings.video_mode"), vmode},
        {ctx.localization.get("settings.deadzone"), dzBuf},
        {ctx.localization.get("settings.reset_theme"), "[X] Reset"}
    };

    const i32 gap = hd1080 ? 8 : 5;
    const i32 rowH = (body.h - static_cast<i32>(kSettingsRowCount - 1) * gap) /
                     static_cast<i32>(kSettingsRowCount);

    for (std::size_t i = 0; i < kSettingsRowCount; ++i) {
        const Rect r{body.x, body.y + static_cast<i32>(i) * (rowH + gap), body.w, rowH};
        const bool focused = (m_focusZone == FocusZone::Content) && (i == m_settingsIndex);
        Color glow = pri;
        glow.a = ctx.ui.animatedFocusAlpha(140);
        gfx.drawRoundedPanel(r, 8, focused ? activeBg : panelBg, focused ? pri : border, focused, glow);

        const i32 halfW = (r.w - 40) / 2;
        const i32 labelX = rtl ? (r.x + r.w - halfW - 20) : (r.x + 20);
        const i32 valX = rtl ? (r.x + 20) : (r.x + 20 + halfW);

        ctx.font.drawString(gfx, Rect{labelX, r.y, halfW, rowH}, FontSize::Body,
                            focused ? textPri : textMut, rows[i].first, rtl);
        ctx.font.drawString(gfx, Rect{valX, r.y, halfW, rowH}, FontSize::Body,
                            focused ? pri : sec, rows[i].second, rtl,
                            rtl ? TextAlign::Left : TextAlign::Right);
    }
}

void DashboardModule::renderInDevSection(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                         const Rect& body, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color sec = ctx.theme.scaled(th.secondary);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    gfx.drawRoundedPanel(body, 14, panelBg, sec, false);
    const std::string title = ctx.localization.get(sectionLocKey(m_section));
    const std::string badge = ctx.localization.get("common.in_development") +
                              "  —  " + sectionTargetMilestone(m_section);
    const i32 inDevIconX = rtl ? (body.x + body.w - 70) : (body.x + 28);
    const i32 inDevTitleX = rtl ? (body.x + 28) : (body.x + 88);
    ctx.ui.drawIcon(gfx, Rect{inDevIconX, body.y + 32, 42, 42}, sectionIcon(m_section), pri);
    ctx.font.drawString(gfx, Rect{inDevTitleX, body.y + 30, body.w - 116, 44},
                        FontSize::Display, textPri, title, rtl);
    ctx.font.drawString(gfx, Rect{body.x + 28, body.y + 98, body.w - 56, 36},
                        FontSize::Heading, sec, badge, rtl);
    ctx.font.drawString(gfx, Rect{body.x + 28, body.y + 150, body.w - 56, 40},
                        FontSize::Body, textMut, ctx.localization.get("common.planned_notice"), rtl);
}

void DashboardModule::renderBottomBar(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                    const Rect& safe, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const bool hd1080 = gfx.display().is1080p;
    const i32 h = hd1080 ? 52 : 40;
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color pri = ctx.theme.scaled(th.primary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    const Rect bar{safe.x, safe.y + safe.h - h, safe.w, h};
    gfx.drawRoundedPanel(bar, 10, panelBg, border, false);

    char perfBuf[64];
    std::snprintf(perfBuf, sizeof(perfBuf), "%.1f ms", ctx.lastFrameMs);
    const std::string hints = "[X] " + ctx.localization.get("controls.cross") +
                              "   [O] " + ctx.localization.get("controls.circle") +
                              "   [Tri] " + ctx.localization.get("controls.triangle") +
                              "   [Sq] " + ctx.localization.get("controls.square") +
                              "   [L1/R1] " + ctx.localization.get("controls.shoulders") +
                              "   |   " + perfBuf;

    ctx.font.drawString(gfx, Rect{bar.x + 18, bar.y, bar.w - 36, h},
                        FontSize::Small, textMut, hints, rtl);
    (void)pri;
}

void DashboardModule::renderContextMenu(GraphicsEngine& gfx, DashboardRuntimeContext& ctx,
                                        const Rect& safe, bool rtl) noexcept {
    const ThemeConfig& th = ctx.theme.config();
    const Color pri = ctx.theme.scaled(th.primary);
    const Color panelBg = mixPanelColor(th.panelBg, th.brightnessPercent);
    const Color activeBg = mixPanelColor(th.panelActiveBg, th.brightnessPercent);
    const Color border = ctx.theme.scaled(th.borderDim);
    const Color textPri = ctx.theme.scaled(th.textPrimary);
    const Color textMut = ctx.theme.scaled(th.textMuted);

    const i32 w = gfx.display().is1080p ? 480 : 380;
    const i32 h = gfx.display().is1080p ? 320 : 260;
    const Rect modal{safe.x + (safe.w - w) / 2, safe.y + (safe.h - h) / 2, w, h};
    gfx.drawRoundedPanel(modal, 14, Color{8, 12, 24, 246}, pri, true, pri);

    ctx.font.drawString(gfx, Rect{modal.x + 20, modal.y + 14, modal.w - 40, 34},
                        FontSize::Heading, pri, ctx.localization.get("app.context_title"), rtl);

    const char* keys[kContextItemCount] = {
        "context.rescan_library",
        "app.context_toggle_lang",
        "context.cycle_theme",
        "context.toggle_favorite",
        "app.context_close"
    };

    const i32 rowH = gfx.display().is1080p ? 44 : 36;
    const i32 rowGap = 8;
    for (std::size_t i = 0; i < kContextItemCount; ++i) {
        const Rect row{modal.x + 20, modal.y + 56 + static_cast<i32>(i) * (rowH + rowGap),
                       modal.w - 40, rowH};
        const bool sel = (m_contextIndex == i);
        gfx.drawRoundedPanel(row, 8, sel ? activeBg : panelBg, sel ? pri : border, sel, pri);
        ctx.font.drawString(gfx, Rect{row.x + 14, row.y, row.w - 28, rowH},
                            FontSize::Body, sel ? textPri : textMut,
                            ctx.localization.get(keys[i]), rtl);
    }
}

} // namespace nexus
