#include "pad_input.hpp"
#include "../core/nexus_error.hpp"

#include <cstdlib>

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <io/pad.h>
#endif

namespace nexus {

PadInput::~PadInput() noexcept {
    shutdown();
}

Result PadInput::init(u8 analogDeadzone, ErrorLog* log) noexcept {
    if (m_initialized) {
        return Result::fail(ErrorCode::AlreadyInitialized);
    }
    setDeadzone(analogDeadzone);

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    if (ioPadInit(7) != 0) {
        if (log) {
            log->push(ErrorSeverity::Critical, ErrorCode::PadInitFailed, "input",
                      "ioPadInit(7) failed.");
        }
        return Result::fail(ErrorCode::PadInitFailed);
    }
#else
    (void)log;
#endif

    m_state = PadState{};
    m_prevHeld = 0;
    m_navHeldMask = 0;
    m_stickDirMask = 0;
    m_repeatTimer = 0.0f;
    m_repeatInitialDone = false;
    m_initialized = true;
    return Result::success();
}

void PadInput::shutdown() noexcept {
    if (!m_initialized) return;
#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    ioPadEnd();
#endif
    m_initialized = false;
}

void PadInput::setDeadzone(u8 deadzone) noexcept {
    if (deadzone < 8) m_deadzone = 8;
    else if (deadzone > 96) m_deadzone = 96;
    else m_deadzone = deadzone;
}

void PadInput::setRepeatTiming(float initialDelaySeconds, float repeatIntervalSeconds) noexcept {
    if (initialDelaySeconds < 0.15f) initialDelaySeconds = 0.15f;
    if (initialDelaySeconds > 1.0f) initialDelaySeconds = 1.0f;
    if (repeatIntervalSeconds < 0.04f) repeatIntervalSeconds = 0.04f;
    if (repeatIntervalSeconds > 0.5f) repeatIntervalSeconds = 0.5f;
    m_initialRepeatDelay = initialDelaySeconds;
    m_repeatInterval = repeatIntervalSeconds;
}

i32 PadInput::applyAxisDeadzone(u8 rawAxis, u8 deadzone) noexcept {
    const i32 centered = static_cast<i32>(rawAxis) - 128;
    if (std::abs(centered) <= static_cast<i32>(deadzone)) {
        return 0;
    }
    return centered;
}

void PadInput::update(float dtSeconds) noexcept {
    if (!m_initialized) return;

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
    padInfo padinfo{};
    padData paddata{};
    if (ioPadGetInfo(&padinfo) != 0 || padinfo.status[0] == 0) {
        updateFromRaw(false, 0, 128, 128, dtSeconds);
        return;
    }
    if (ioPadGetData(0, &paddata) != 0 || paddata.len == 0) {
        updateFromRaw(true, m_prevHeld, 128, 128, dtSeconds);
        return;
    }

    u32 mask = 0;
    if (paddata.BTN_UP)       mask |= static_cast<u32>(PadButton::Up);
    if (paddata.BTN_DOWN)     mask |= static_cast<u32>(PadButton::Down);
    if (paddata.BTN_LEFT)     mask |= static_cast<u32>(PadButton::Left);
    if (paddata.BTN_RIGHT)    mask |= static_cast<u32>(PadButton::Right);
    if (paddata.BTN_CROSS)    mask |= static_cast<u32>(PadButton::Cross);
    if (paddata.BTN_CIRCLE)   mask |= static_cast<u32>(PadButton::Circle);
    if (paddata.BTN_SQUARE)   mask |= static_cast<u32>(PadButton::Square);
    if (paddata.BTN_TRIANGLE) mask |= static_cast<u32>(PadButton::Triangle);
    if (paddata.BTN_L1)       mask |= static_cast<u32>(PadButton::L1);
    if (paddata.BTN_R1)       mask |= static_cast<u32>(PadButton::R1);
    if (paddata.BTN_L2)       mask |= static_cast<u32>(PadButton::L2);
    if (paddata.BTN_R2)       mask |= static_cast<u32>(PadButton::R2);
    if (paddata.BTN_START)    mask |= static_cast<u32>(PadButton::Start);
    if (paddata.BTN_SELECT)   mask |= static_cast<u32>(PadButton::Select);
    if (paddata.BTN_L3)       mask |= static_cast<u32>(PadButton::L3);
    if (paddata.BTN_R3)       mask |= static_cast<u32>(PadButton::R3);

    updateFromRaw(true, mask, static_cast<u8>(paddata.ANA_L_H), static_cast<u8>(paddata.ANA_L_V), dtSeconds);
#else
    (void)dtSeconds;
#endif
}

void PadInput::updateFromRaw(bool connected, u32 rawButtons, u8 rawStickX, u8 rawStickY, float dtSeconds) noexcept {
    m_state.connected = connected;
    if (!connected) {
        m_state.held = 0;
        m_state.pressed = 0;
        m_state.released = m_prevHeld;
        m_state.repeated = 0;
        m_state.leftStickX = 0;
        m_state.leftStickY = 0;
        m_prevHeld = 0;
        m_navHeldMask = 0;
        m_stickDirMask = 0;
        m_repeatTimer = 0.0f;
        m_repeatInitialDone = false;
        return;
    }

    if (dtSeconds < 0.0f) dtSeconds = 0.0f;
    if (dtSeconds > 0.1f) dtSeconds = 0.1f;

    m_state.leftStickX = applyAxisDeadzone(rawStickX, m_deadzone);
    m_state.leftStickY = applyAxisDeadzone(rawStickY, m_deadzone);

    // Schmitt-trigger hysteresis prevents stick threshold jitter from bouncing pressed events
    constexpr i32 kHysteresis = 6;
    const i32 enterThreshold = static_cast<i32>(m_deadzone) + kHysteresis;
    const i32 rawCx = static_cast<i32>(rawStickX) - 128;
    const i32 rawCy = static_cast<i32>(rawStickY) - 128;

    u32 nextStickDirs = 0;
    const bool wasLeft  = (m_stickDirMask & static_cast<u32>(PadButton::Left)) != 0;
    const bool wasRight = (m_stickDirMask & static_cast<u32>(PadButton::Right)) != 0;
    const bool wasUp    = (m_stickDirMask & static_cast<u32>(PadButton::Up)) != 0;
    const bool wasDown  = (m_stickDirMask & static_cast<u32>(PadButton::Down)) != 0;

    if (rawCx < (wasLeft ? -static_cast<i32>(m_deadzone) : -enterThreshold)) {
        nextStickDirs |= static_cast<u32>(PadButton::Left);
    } else if (rawCx > (wasRight ? static_cast<i32>(m_deadzone) : enterThreshold)) {
        nextStickDirs |= static_cast<u32>(PadButton::Right);
    }
    if (rawCy < (wasUp ? -static_cast<i32>(m_deadzone) : -enterThreshold)) {
        nextStickDirs |= static_cast<u32>(PadButton::Up);
    } else if (rawCy > (wasDown ? static_cast<i32>(m_deadzone) : enterThreshold)) {
        nextStickDirs |= static_cast<u32>(PadButton::Down);
    }
    m_stickDirMask = nextStickDirs;

    const u32 combined = rawButtons | m_stickDirMask;

    m_state.held = combined;
    m_state.pressed = combined & (~m_prevHeld);
    m_state.released = (~combined) & m_prevHeld;
    m_prevHeld = combined;

    const u32 dirMask = static_cast<u32>(PadButton::Up) |
                        static_cast<u32>(PadButton::Down) |
                        static_cast<u32>(PadButton::Left) |
                        static_cast<u32>(PadButton::Right);
    const u32 curDirs = combined & dirMask;
    m_state.repeated = 0;

    if (curDirs == 0) {
        m_navHeldMask = 0;
        m_repeatTimer = 0.0f;
        m_repeatInitialDone = false;
    } else if (curDirs != m_navHeldMask) {
        m_navHeldMask = curDirs;
        m_repeatTimer = 0.0f;
        m_repeatInitialDone = false;
    } else {
        m_repeatTimer += dtSeconds;
        const float threshold = m_repeatInitialDone ? m_repeatInterval : m_initialRepeatDelay;
        if (m_repeatTimer >= threshold) {
            m_repeatTimer -= threshold;
            m_repeatInitialDone = true;
            m_state.repeated = curDirs;
        }
    }
}

} // namespace nexus
