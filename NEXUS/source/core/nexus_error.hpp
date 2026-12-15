#pragma once

#include "nexus_types.hpp"
#include <array>

namespace nexus {

enum class ErrorSeverity : u8 {
    Info = 0,
    Warning = 1,
    Error = 2,
    Critical = 3
};

struct ErrorRecord {
    u64 sequence;
    ErrorCode code;
    ErrorSeverity severity;
    char module[24];
    char message[96];
};

class ErrorLog {
public:
    static constexpr std::size_t kCapacity = 64;

    ErrorLog() noexcept;

    void clear() noexcept;
    void push(ErrorSeverity severity,
              ErrorCode code,
              const char* moduleName,
              const char* message) noexcept;

    std::size_t count() const noexcept;
    u64 totalRecorded() const noexcept;
    bool getAt(std::size_t indexFromOldest, ErrorRecord& out) const noexcept;
    bool latest(ErrorRecord& out) const noexcept;

    static const char* codeToString(ErrorCode code) noexcept;
    static const char* severityToString(ErrorSeverity severity) noexcept;

private:
    std::array<ErrorRecord, kCapacity> m_ring{};
    std::size_t m_head{0};
    std::size_t m_count{0};
    u64 m_sequence{0};
};

} // namespace nexus
