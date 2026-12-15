#include "localization_engine.hpp"
#include "arabic_shaper.hpp"
#include "../core/nexus_error.hpp"
#include "../storage/storage_engine.hpp"

namespace nexus {

Result LocalizationEngine::loadLanguage(LanguageCode lang,
                                        const StorageEngine& storage,
                                        const char* enPath,
                                        const char* arPath,
                                        ErrorLog* log) {
    std::string enText;
    std::string arText;

    const Result enRes = storage.readTextFile(enPath, enText, StorageEngine::kMaxConfigFileBytes, log);
    const Result arRes = storage.readTextFile(arPath, arText, StorageEngine::kMaxConfigFileBytes, log);

    if (!enRes.ok() && !arRes.ok()) {
        return enRes;
    }

    return loadFromJsonStrings(lang, enText, arText, log);
}

Result LocalizationEngine::loadFromJsonStrings(LanguageCode lang,
                                               const std::string& enJson,
                                               const std::string& arJson,
                                               ErrorLog* log) {
    if (!enJson.empty()) {
        const Result r = JsonReader::parseFlatObject(enJson, m_enEntries);
        if (!r.ok()) {
            if (log) {
                log->push(ErrorSeverity::Error, ErrorCode::ParseError, "localization",
                          "Failed to parse en.json");
            }
            return r;
        }
    }

    if (!arJson.empty()) {
        const Result r = JsonReader::parseFlatObject(arJson, m_arEntries);
        if (!r.ok()) {
            if (log) {
                log->push(ErrorSeverity::Error, ErrorCode::ParseError, "localization",
                          "Failed to parse ar.json");
            }
            return r;
        }
    }

    m_activeLang = lang;
    return Result::success();
}

Result LocalizationEngine::setLanguage(LanguageCode lang) noexcept {
    m_activeLang = lang;
    return Result::success();
}

const std::string* LocalizationEngine::findInList(const std::vector<JsonEntry>& list,
                                                  const std::string& key) noexcept {
    for (const auto& entry : list) {
        if (entry.key == key) {
            return &entry.value;
        }
    }
    return nullptr;
}

const std::string& LocalizationEngine::get(const std::string& key) const noexcept {
    if (m_activeLang == LanguageCode::Arabic) {
        if (const std::string* val = findInList(m_arEntries, key)) {
            return *val;
        }
    }
    if (const std::string* val = findInList(m_enEntries, key)) {
        return *val;
    }
    return key;
}

std::vector<u32> LocalizationEngine::getVisualText(const std::string& key) const {
    const std::string& raw = get(key);
    return ArabicShaper::toVisualOrder(raw, isRtl());
}

std::size_t LocalizationEngine::activeEntryCount() const noexcept {
    return (m_activeLang == LanguageCode::Arabic) ? m_arEntries.size() : m_enEntries.size();
}

} // namespace nexus
