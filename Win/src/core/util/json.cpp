#include "util/json.h"

#include <charconv>
#include <cmath>
#include <cstdio>

namespace aum::json {

namespace {

const Value kNull;
constexpr int kMaxDepth = 128;

class Parser {
public:
    explicit Parser(std::string_view s) : m_s(s) {}

    Result<Value> run() {
        skipWs();
        auto v = parseValue(0);
        if (!v) {
            return v;
        }
        skipWs();
        if (m_pos != m_s.size()) {
            return error("trailing characters");
        }
        return v;
    }

private:
    std::string_view m_s;
    std::size_t m_pos = 0;

    std::unexpected<Error> error(const char* what) const {
        return fail(ErrorCode::Parse, std::string("json: ") + what + " at offset " + std::to_string(m_pos));
    }

    void skipWs() {
        while (m_pos < m_s.size()) {
            char c = m_s[m_pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++m_pos;
            } else {
                break;
            }
        }
    }

    bool consume(std::string_view lit) {
        if (m_s.substr(m_pos, lit.size()) == lit) {
            m_pos += lit.size();
            return true;
        }
        return false;
    }

    Result<Value> parseValue(int depth) {
        if (depth > kMaxDepth) {
            return error("nesting too deep");
        }
        if (m_pos >= m_s.size()) {
            return error("unexpected end");
        }
        char c = m_s[m_pos];
        switch (c) {
        case '{': return parseObject(depth);
        case '[': return parseArray(depth);
        case '"': {
            auto s = parseString();
            if (!s) {
                return std::unexpected(s.error());
            }
            return Value(std::move(*s));
        }
        case 't':
            if (consume("true")) {
                return Value(true);
            }
            return error("invalid literal");
        case 'f':
            if (consume("false")) {
                return Value(false);
            }
            return error("invalid literal");
        case 'n':
            if (consume("null")) {
                return Value();
            }
            return error("invalid literal");
        default:
            if (c == '-' || (c >= '0' && c <= '9')) {
                return parseNumber();
            }
            return error("unexpected character");
        }
    }

    Result<Value> parseNumber() {
        std::size_t start = m_pos;
        if (m_s[m_pos] == '-') {
            ++m_pos;
        }
        auto digits = [&] {
            std::size_t b = m_pos;
            while (m_pos < m_s.size() && m_s[m_pos] >= '0' && m_s[m_pos] <= '9') {
                ++m_pos;
            }
            return m_pos > b;
        };
        if (!digits()) {
            return error("invalid number");
        }
        if (m_pos < m_s.size() && m_s[m_pos] == '.') {
            ++m_pos;
            if (!digits()) {
                return error("invalid number");
            }
        }
        if (m_pos < m_s.size() && (m_s[m_pos] == 'e' || m_s[m_pos] == 'E')) {
            ++m_pos;
            if (m_pos < m_s.size() && (m_s[m_pos] == '+' || m_s[m_pos] == '-')) {
                ++m_pos;
            }
            if (!digits()) {
                return error("invalid number");
            }
        }
        double d = 0;
        auto [ptr, ec] = std::from_chars(m_s.data() + start, m_s.data() + m_pos, d);
        if (ec != std::errc() && ec != std::errc::result_out_of_range) {
            return error("invalid number");
        }
        return Value(d);
    }

    static void appendUtf8(std::string& out, std::uint32_t cp) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    bool readHex4(std::uint32_t& out) {
        if (m_pos + 4 > m_s.size()) {
            return false;
        }
        out = 0;
        for (int i = 0; i < 4; ++i) {
            char c = m_s[m_pos++];
            out <<= 4;
            if (c >= '0' && c <= '9') {
                out |= static_cast<std::uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                out |= static_cast<std::uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                out |= static_cast<std::uint32_t>(c - 'A' + 10);
            } else {
                return false;
            }
        }
        return true;
    }

    Result<std::string> parseString() {
        ++m_pos; // '"'
        std::string out;
        while (true) {
            if (m_pos >= m_s.size()) {
                return error("unterminated string");
            }
            char c = m_s[m_pos++];
            if (c == '"') {
                return out;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                return error("control character in string");
            }
            if (c != '\\') {
                out += c;
                continue;
            }
            if (m_pos >= m_s.size()) {
                return error("unterminated escape");
            }
            char e = m_s[m_pos++];
            switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                std::uint32_t cp = 0;
                if (!readHex4(cp)) {
                    return error("invalid \\u escape");
                }
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    std::uint32_t lo = 0;
                    if (!consume("\\u") || !readHex4(lo) || lo < 0xDC00 || lo > 0xDFFF) {
                        return error("invalid surrogate pair");
                    }
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    return error("lone low surrogate");
                }
                appendUtf8(out, cp);
                break;
            }
            default: return error("invalid escape");
            }
        }
    }

    Result<Value> parseArray(int depth) {
        ++m_pos; // '['
        Array arr;
        skipWs();
        if (m_pos < m_s.size() && m_s[m_pos] == ']') {
            ++m_pos;
            return Value(std::move(arr));
        }
        while (true) {
            skipWs();
            auto v = parseValue(depth + 1);
            if (!v) {
                return v;
            }
            arr.push_back(std::move(*v));
            skipWs();
            if (m_pos >= m_s.size()) {
                return error("unterminated array");
            }
            char c = m_s[m_pos++];
            if (c == ']') {
                return Value(std::move(arr));
            }
            if (c != ',') {
                return error("expected ',' or ']'");
            }
        }
    }

    Result<Value> parseObject(int depth) {
        ++m_pos; // '{'
        Object obj;
        skipWs();
        if (m_pos < m_s.size() && m_s[m_pos] == '}') {
            ++m_pos;
            return Value(std::move(obj));
        }
        while (true) {
            skipWs();
            if (m_pos >= m_s.size() || m_s[m_pos] != '"') {
                return error("expected key");
            }
            auto key = parseString();
            if (!key) {
                return std::unexpected(key.error());
            }
            skipWs();
            if (m_pos >= m_s.size() || m_s[m_pos] != ':') {
                return error("expected ':'");
            }
            ++m_pos;
            skipWs();
            auto v = parseValue(depth + 1);
            if (!v) {
                return v;
            }
            obj.emplace_back(std::move(*key), std::move(*v));
            skipWs();
            if (m_pos >= m_s.size()) {
                return error("unterminated object");
            }
            char c = m_s[m_pos++];
            if (c == '}') {
                return Value(std::move(obj));
            }
            if (c != ',') {
                return error("expected ',' or '}'");
            }
        }
    }
};

void dumpString(std::string& out, std::string_view s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", c);
                out += buf;
            } else {
                out += static_cast<char>(c);
            }
        }
    }
    out += '"';
}

void dumpNumber(std::string& out, double d) {
    if (!std::isfinite(d)) {
        out += "null";
        return;
    }
    char buf[32];
    if (d == std::floor(d) && std::fabs(d) < 1e15) {
        auto [p, ec] = std::to_chars(buf, buf + sizeof buf, static_cast<long long>(d));
        out.append(buf, p);
    } else {
        auto [p, ec] = std::to_chars(buf, buf + sizeof buf, d);
        out.append(buf, p);
    }
}

void dumpValue(std::string& out, const Value& v, int indent, int level) {
    auto newline = [&](int lvl) {
        if (indent >= 0) {
            out += '\n';
            out.append(static_cast<std::size_t>(indent * lvl), ' ');
        }
    };
    switch (v.type()) {
    case Value::Type::Null: out += "null"; break;
    case Value::Type::Bool: out += v.asBool() ? "true" : "false"; break;
    case Value::Type::Number: dumpNumber(out, v.asNumber()); break;
    case Value::Type::String: dumpString(out, *v.getString()); break;
    case Value::Type::Array: {
        const auto& arr = *v.asArray();
        out += '[';
        for (std::size_t i = 0; i < arr.size(); ++i) {
            if (i) {
                out += ',';
            }
            newline(level + 1);
            dumpValue(out, arr[i], indent, level + 1);
        }
        if (!arr.empty()) {
            newline(level);
        }
        out += ']';
        break;
    }
    case Value::Type::Object: {
        const auto& obj = *v.asObject();
        out += '{';
        for (std::size_t i = 0; i < obj.size(); ++i) {
            if (i) {
                out += ',';
            }
            newline(level + 1);
            dumpString(out, obj[i].first);
            out += indent >= 0 ? ": " : ":";
            dumpValue(out, obj[i].second, indent, level + 1);
        }
        if (!obj.empty()) {
            newline(level);
        }
        out += '}';
        break;
    }
    }
}

} // namespace

const Value& Value::operator[](std::string_view key) const {
    if (const auto* obj = asObject()) {
        for (const auto& [k, v] : *obj) {
            if (k == key) {
                return v;
            }
        }
    }
    return kNull;
}

const Value& Value::operator[](std::size_t index) const {
    if (const auto* arr = asArray(); arr && index < arr->size()) {
        return (*arr)[index];
    }
    return kNull;
}

bool Value::contains(std::string_view key) const {
    if (const auto* obj = asObject()) {
        for (const auto& kv : *obj) {
            if (kv.first == key) {
                return true;
            }
        }
    }
    return false;
}

std::optional<bool> Value::getBool() const {
    if (const auto* b = std::get_if<bool>(&m_v)) {
        return *b;
    }
    return std::nullopt;
}

std::optional<double> Value::getNumber() const {
    if (const auto* d = std::get_if<double>(&m_v)) {
        return *d;
    }
    return std::nullopt;
}

std::optional<std::int64_t> Value::getInt() const {
    if (const auto* d = std::get_if<double>(&m_v); d && std::isfinite(*d) && std::fabs(*d) < 9.2e18) {
        return static_cast<std::int64_t>(*d);
    }
    return std::nullopt;
}

std::optional<std::string_view> Value::getString() const {
    if (const auto* s = std::get_if<std::string>(&m_v)) {
        return std::string_view(*s);
    }
    return std::nullopt;
}

std::string Value::asString(std::string_view def) const {
    if (auto s = getString()) {
        return std::string(*s);
    }
    return std::string(def);
}

Value& Value::set(std::string_view key, Value v) {
    if (isNull()) {
        m_v = Object{};
    }
    auto* obj = std::get_if<Object>(&m_v);
    if (!obj) {
        return *this;
    }
    for (auto& kv : *obj) {
        if (kv.first == key) {
            kv.second = std::move(v);
            return *this;
        }
    }
    obj->emplace_back(std::string(key), std::move(v));
    return *this;
}

Value& Value::push(Value v) {
    if (isNull()) {
        m_v = Array{};
    }
    if (auto* arr = std::get_if<Array>(&m_v)) {
        arr->push_back(std::move(v));
    }
    return *this;
}

Result<Value> parse(std::string_view text) {
    // Skip a UTF-8 BOM if present.
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.remove_prefix(3);
    }
    return Parser(text).run();
}

std::string dump(const Value& v, int indent) {
    std::string out;
    dumpValue(out, v, indent, 0);
    return out;
}

} // namespace aum::json
