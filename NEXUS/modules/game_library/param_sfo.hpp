#pragma once

#include "../../source/core/nexus_types.hpp"
#include <string>
#include <vector>

namespace nexus {

class ErrorLog;

struct ParamSfoMetadata {
    std::string title;
    std::string titleId;
    std::string category;
    std::string version;
    std::string appVer;
    bool valid{false};
};

// Bounds-checked parser for Sony PS3 PARAM.SFO binary files (\x00PSF).
class ParamSfoParser {
public:
    static constexpr std::size_t kMaxSfoBytes = 256u * 1024u;
    static constexpr u32 kMaxEntries = 256u;

    static Result parseFromMemory(const u8* data, std::size_t size,
                                  ParamSfoMetadata& outMeta,
                                  ErrorLog* log = nullptr);

    static Result parseFile(const char* path,
                            ParamSfoMetadata& outMeta,
                            ErrorLog* log = nullptr);
};

} // namespace nexus
