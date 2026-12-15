#include "json_reader.hpp"

namespace nexus {

namespace {

class Cursor {
public:
    explicit Cursor(const std::string& src) noexcept : m_src(src) {}

    void skipWs() noexcept {
        while (m_pos < m_src.size()) {
            const char c = m_src[m_pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++m_pos;
            } else {
                break;
            }
        }
    }

    bool eof() const noexcept { return m_pos >= m_src.size(); }
    char peek() const noexcept { return eof() ? '\0' : m_src[m_pos]; }
    char get() noexcept { return eof() ? '\0' : m_src[m_pos++]; }

    bool consume(char expected) noexcept {
        skipWs();
        if (peek() == expected) {
            ++m_pos;
            return true;
        }
        return false;
    }

    bool parseString(std::string& out) {
        skipWs();
        if (get() != '"') return false;
        out.clear();
        while (!eof()) {
            const char c = get();
            if (c == '"') {
                return true;
            }
            if (c == '\\') {
                if (eof()) return false;
                const char esc = get();
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        u32 cp = 0;
                        if (!parseHex4(cp)) return false;
                        appendUtf8(cp, out);
                        break;
                    }
                    default:
                        return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool skipPrimitive() noexcept {
        skipWs();
        const std::size_t start = m_pos;
        while (!eof()) {
            const char c = peek();
            if (c == ',' || c == '}' || c == ']' || c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                break;
            }
            ++m_pos;
        }
        return m_pos > start;
    }

private:
    bool parseHex4(u32& out) noexcept {
        out = 0;
        for (int i = 0; i < 4; ++i) {
            if (eof()) return false;
            const char c = get();
            u32 nibble = 0;
            if (c >= '0' && c <= '9') nibble = static_cast<u32>(c - '0');
            else if (c >= 'a' && c <= 'f') nibble = static_cast<u32>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') nibble = static_cast<u32>(c - 'A' + 10);
            else return false;
            out = (out << 4) | nibble;
        }
        return true;
    }

    static void appendUtf8(u32 cp, std::string& out) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    const std::string& m_src;
    std::size_t m_pos{0};
};

bool parseObjectRecursive(Cursor& cur,
                          const std::string& prefix,
                          std::vector<JsonEntry>& out,
                          int depth) {
    if (depth > 8) return false;
    if (!cur.consume('{')) return false;
    cur.skipWs();
    if (cur.peek() == '}') {
        cur.get();
        return true;
    }

    std::string key;
    std::string val;
    while (!cur.eof()) {
        if (!cur.parseString(key)) return false;
        if (!cur.consume(':')) return false;

        const std::string fullKey = prefix.empty() ? key : (prefix + "." + key);
        cur.skipWs();
        const char next = cur.peek();
        if (next == '{') {
            if (!parseObjectRecursive(cur, fullKey, out, depth + 1)) return false;
        } else if (next == '"') {
            if (!cur.parseString(val)) return false;
            out.push_back(JsonEntry{fullKey, val});
        } else {
            if (!cur.skipPrimitive()) return false;
        }

        cur.skipWs();
        if (cur.peek() == ',') {
            cur.get();
            continue;
        }
        if (cur.peek() == '}') {
            cur.get();
            return true;
        }
        return false;
    }
    return false;
}

} // namespace

Result JsonReader::parseFlatObject(const std::string& jsonText,
                                   std::vector<JsonEntry>& outEntries) noexcept {
    outEntries.clear();
    Cursor cur(jsonText);
    if (!parseObjectRecursive(cur, "", outEntries, 0)) {
        outEntries.clear();
        return Result::fail(ErrorCode::ParseError);
    }
    cur.skipWs();
    if (!cur.eof()) {
        outEntries.clear();
        return Result::fail(ErrorCode::ParseError);
    }
    return Result::success();
}

} // namespace nexus
