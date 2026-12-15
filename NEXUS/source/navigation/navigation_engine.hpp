#pragma once

#include "../core/nexus_types.hpp"
#include "pad_input.hpp"
#include <cstddef>

namespace nexus {

enum class NavAction : u8 {
    None = 0,
    Confirm,
    Back,
    ToggleContextMenu,
    SwitchLanguage,
    ToggleDiagnostics,
    CloseContextMenu
};

struct SectionItem {
    const char* locKey;
    u32 requiredCap;
    bool activeInM1;
};

class NavigationEngine {
public:
    static constexpr std::size_t kSectionCount = 18;
    static constexpr std::size_t kContextItemCount = 3;

    NavigationEngine() noexcept = default;

    // Processes PadState taking layout direction (RTL vs LTR) into account.
    NavAction processInput(const PadState& pad, bool rtl) noexcept;

    std::size_t activeSectionIndex() const noexcept { return m_sectionIndex; }
    std::size_t focusedTileIndex() const noexcept { return m_tileIndex; }
    bool isContextMenuOpen() const noexcept { return m_contextOpen; }
    std::size_t contextSelectedIndex() const noexcept { return m_contextIndex; }

    void setSectionIndex(std::size_t idx) noexcept;
    void setContextMenuOpen(bool open) noexcept;

    static const SectionItem& sectionAt(std::size_t idx) noexcept;

private:
    std::size_t m_sectionIndex{0};
    std::size_t m_tileIndex{0};
    bool m_contextOpen{false};
    std::size_t m_contextIndex{0};
};

} // namespace nexus
