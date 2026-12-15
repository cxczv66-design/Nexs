#include "navigation_engine.hpp"

namespace nexus {

namespace {

constexpr SectionItem kSections[NavigationEngine::kSectionCount] = {
    {"modules.home",      CAP_NONE,                             true},
    {"modules.store",     CAP_NETWORK_HTTP | CAP_HDD0_WRITE,    false},
    {"modules.free_play", CAP_NETWORK_HTTP | CAP_HDD0_WRITE,    false},
    {"modules.library",   CAP_HDD0_READ | CAP_USB_ACCESS,       false},
    {"modules.downloads", CAP_NETWORK_HTTP | CAP_HDD0_WRITE,    false},
    {"modules.pkg",       CAP_HDD0_WRITE | CAP_PKG_INSTALL,     false},
    {"modules.disc",      CAP_BDVD_READ | CAP_HDD0_WRITE,       false},
    {"modules.files",     CAP_HDD0_WRITE | CAP_USB_ACCESS,      false},
    {"modules.mods",      CAP_HDD0_WRITE,                       false},
    {"modules.saves",     CAP_HDD0_WRITE | CAP_USB_ACCESS,      false},
    {"modules.updates",   CAP_NETWORK_HTTP | CAP_HDD0_WRITE,    false},
    {"modules.covers",    CAP_HDD0_WRITE,                       false},
    {"modules.system",    CAP_TEMP_READ,                        false},
    {"modules.storage",   CAP_HDD0_READ,                        false},
    {"modules.backup",    CAP_HDD0_WRITE | CAP_USB_ACCESS,      false},
    {"modules.themes",    CAP_HDD0_READ,                        false},
    {"modules.network",   CAP_NETWORK_HTTP,                     false},
    {"modules.favorites", CAP_HDD0_WRITE,                       false}
};

} // namespace

const SectionItem& NavigationEngine::sectionAt(std::size_t idx) noexcept {
    return kSections[idx % kSectionCount];
}

void NavigationEngine::setSectionIndex(std::size_t idx) noexcept {
    m_sectionIndex = idx % kSectionCount;
    m_tileIndex = 0;
}

void NavigationEngine::setContextMenuOpen(bool open) noexcept {
    m_contextOpen = open;
    if (open) {
        m_contextIndex = 0;
    }
}

NavAction NavigationEngine::processInput(const PadState& pad, bool rtl) noexcept {
    if (pad.isPressed(PadButton::Triangle)) {
        setContextMenuOpen(!m_contextOpen);
        return NavAction::ToggleContextMenu;
    }

    if (pad.isPressed(PadButton::Square)) {
        return NavAction::SwitchLanguage;
    }

    if (m_contextOpen) {
        if (pad.isNavTriggered(PadButton::Up)) {
            m_contextIndex = (m_contextIndex + kContextItemCount - 1) % kContextItemCount;
        } else if (pad.isNavTriggered(PadButton::Down)) {
            m_contextIndex = (m_contextIndex + 1) % kContextItemCount;
        } else if (pad.isPressed(PadButton::Circle)) {
            m_contextOpen = false;
            return NavAction::CloseContextMenu;
        } else if (pad.isPressed(PadButton::Cross)) {
            if (m_contextIndex == 0) {
                return NavAction::SwitchLanguage;
            }
            if (m_contextIndex == 1) {
                return NavAction::ToggleDiagnostics;
            }
            m_contextOpen = false;
            return NavAction::CloseContextMenu;
        }
        return NavAction::None;
    }

    // L1 / R1 or D-Pad/Analog Left & Right switch sections (RTL-aware, single advance per frame)
    const bool prevSection = rtl ? pad.isPressed(PadButton::R1) : pad.isPressed(PadButton::L1);
    const bool nextSection = rtl ? pad.isPressed(PadButton::L1) : pad.isPressed(PadButton::R1);
    const bool navPrev = rtl ? pad.isNavTriggered(PadButton::Right) : pad.isNavTriggered(PadButton::Left);
    const bool navNext = rtl ? pad.isNavTriggered(PadButton::Left)  : pad.isNavTriggered(PadButton::Right);

    if (prevSection || navPrev) {
        m_sectionIndex = (m_sectionIndex + kSectionCount - 1) % kSectionCount;
        m_tileIndex = 0;
    } else if (nextSection || navNext) {
        m_sectionIndex = (m_sectionIndex + 1) % kSectionCount;
        m_tileIndex = 0;
    }

    // Vertical D-Pad navigates the 3-card preview grid within the active view
    constexpr std::size_t kTilesPerSection = 3;
    if (pad.isNavTriggered(PadButton::Down)) {
        m_tileIndex = (m_tileIndex + 1) % kTilesPerSection;
    } else if (pad.isNavTriggered(PadButton::Up)) {
        m_tileIndex = (m_tileIndex + kTilesPerSection - 1) % kTilesPerSection;
    }

    if (pad.isPressed(PadButton::Cross)) {
        return NavAction::Confirm;
    }
    if (pad.isPressed(PadButton::Circle)) {
        return NavAction::Back;
    }

    return NavAction::None;
}

} // namespace nexus
