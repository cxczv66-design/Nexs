#pragma once

#include "../core/nexus_types.hpp"
#include <string>
#include <vector>

namespace nexus {

struct JsonEntry {
    std::string key;
    std::string value;
};

// Lightweight, exception-free UTF-8 JSON object reader for localization dictionaries.
// Flattens nested objects with dot notation (e.g., {"app":{"title":"NEXUS"}} -> "app.title").
class JsonReader {
public:
    static Result parseFlatObject(const std::string& jsonText,
                                  std::vector<JsonEntry>& outEntries) noexcept;
};

} // namespace nexus
