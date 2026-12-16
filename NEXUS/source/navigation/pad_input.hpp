#pragma once

#include "../core/nexus_types.hpp"

namespace nexus {

class ErrorLog;

enum class PadButton : u32 {
    None     = 0u,
    Up       = 1u << 0,
    Down     = 1u << 1,
    Left     = 1u << 2,
    Right    = 1u << 3,
    Cross    = 1u << 4,
    Circle   = 1u << 5,
    Square   = 1u << 6,
    Triangle = 1u << 7,
    L1       = 1u << 8,
    R1       = 1u << 9,
    L2       = 1u << 10,
    R2       = 1u << 11,
    Start    = 1u << 12,
    Select   = 1u << 13,
    L3       = 1u << 14,
    R3       = 1u << 15
};

struct PadState {
    bool connected{false};
    u32 held{0};
    u32 pressed{0};   // Rising edge this frame
    u32 released{0};  // Falling edge this frame
    u32 repeated{0};  // Directional auto-repeat (D-Pad / Analog)
    i32 leftStickX{0}; // Normalized -128..127 (after deadzone)
    i32 leftStickY{0}; // Normalized -128..127 (after deadzone)

    bool isHeld(PadButton b) const noexcept { return (held & static_cast<u32>(b)) != 0; }
    bool isPressed(PadButton b) const noexcept { return (pressed & static_cast<u32>(b)) != 0; }
    bool isNavTriggered(PadButton b) const noexcept {
        return ((pressed | repeated) & static_cast<u32>(b)) != 0;
    }
};

class PadInput {
public:
    PadInput() noexcept = default;
    ~PadInput() noexcept;

    Result init(u8 analogDeadzone = 28, ErrorLog* log = nullptr) noexcept;
    void shutdown() noexcept;

    void setDeadzone(u8 deadzone) noexcept;
    u8 deadzone() const noexcept { return m_deadzone; }
    void setRepeatTiming(float initialDelaySeconds, float repeatIntervalSeconds) noexcept;
    float initialRepeatDelay() const noexcept { return m_initialRepeatDelay; }
    float repeatInterval() const noexcept { return m_repeatInterval; }

    // Polls PS3 pad port 0
    void update(float dtSeconds) noexcept;

    // Host test injection helper: computes held/pressed/released/repeated from raw mask + stick
    void updateFromRaw(bool connected, u32 rawButtons, u8 rawStickX, u8 rawStickY, float dtSeconds) noexcept;

    const PadState& state() const noexcept { return m_state; }

    static i32 applyAxisDeadzone(u8 rawAxis, u8 deadzone) noexcept;

private:
    bool m_initialized{false};
    u8 m_deadzone{28};
    float m_initialRepeatDelay{0.35f};
    float m_repeatInterval{0.11f};
    PadState m_state{};
    u32 m_prevHeld{0};
    u32 m_navHeldMask{0};
    u32 m_stickDirMask{0};
    float m_repeatTimer{0.0f};
    bool m_repeatInitialDone{false};
};

} // namespace nexus
