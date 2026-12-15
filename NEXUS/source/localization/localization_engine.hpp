#pragma once

#include "../core/nexus_config.hpp"
#include "../core/nexus_types.hpp"
#include "json_reader.hpp"
#include <string>
#include <vector>

namespace nexus {

class StorageEngine;
class ErrorLog;

class LocalizationEngine {
public:
    LocalizationEngine() noexcept = default;

    Result loadLanguage(LanguageCode lang,
                        const StorageEngine& storage,
                        const char* enPath,
                        const char* arPath,
                        ErrorLog* log = nullptr);

    Result loadFromJsonStrings(LanguageCode lang,
                               const std::string& enJson,
                               const std::string& arJson,
                               ErrorLog* log = nullptr);

    Result setLanguage(LanguageCode lang) noexcept;
    LanguageCode currentLanguage() const noexcept { return m_activeLang; }
    bool isRtl() const noexcept { return m_activeLang == LanguageCode::Arabic; }

    // Looks up key in active dictionary; falls back to English, then returns key itself.
    const std::string& get(const std::string& key) const noexcept;

    // Returns visual left-to-right codepoints ready for framebuffer rendering.
    std::vector<u32> getVisualText(const std::string& key) const;

    std::size_t activeEntryCount() const noexcept;

private:
    static const std::string* findInList(const std::vector<JsonEntry>& list,
                                         const std::string& key) noexcept;

    LanguageCode m_activeLang{LanguageCode::English};
    std::vector<JsonEntry> m_enEntries;
    std::vector<JsonEntry> m_arEntries;
};

} // namespace nexus
