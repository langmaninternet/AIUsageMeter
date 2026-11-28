#pragma once

// DOM JSON tối giản (ADR 0002). Đủ cho: đọc response/credential/JSONL, ghi config và --status --json.
// Số lưu dạng double (số nguyên chính xác tới 2^53, đủ cho epoch giây/mili giây).

#include "model/error.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace aum::json {

class Value;
using Array = std::vector<Value>;
using Object = std::vector<std::pair<std::string, Value>>; // giữ thứ tự key

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool b) : m_v(b) {}
    Value(double d) : m_v(d) {}
    Value(int i) : m_v(static_cast<double>(i)) {}
    Value(std::int64_t i) : m_v(static_cast<double>(i)) {}
    Value(const char* s) : m_v(std::string(s)) {}
    Value(std::string s) : m_v(std::move(s)) {}
    Value(std::string_view s) : m_v(std::string(s)) {}
    Value(Array a) : m_v(std::move(a)) {}
    Value(Object o) : m_v(std::move(o)) {}

    static Value object() { return Value(Object{}); }
    static Value array() { return Value(Array{}); }

    Type type() const { return static_cast<Type>(m_v.index()); }
    bool isNull() const { return type() == Type::Null; }
    bool isBool() const { return type() == Type::Bool; }
    bool isNumber() const { return type() == Type::Number; }
    bool isString() const { return type() == Type::String; }
    bool isArray() const { return type() == Type::Array; }
    bool isObject() const { return type() == Type::Object; }

    // Truy cập an toàn: sai kiểu / thiếu key trả về Value null tĩnh, không ném lỗi.
    const Value& operator[](std::string_view key) const;
    const Value& operator[](std::size_t index) const;
    bool contains(std::string_view key) const;

    std::optional<bool> getBool() const;
    std::optional<double> getNumber() const;
    std::optional<std::int64_t> getInt() const;
    std::optional<std::string_view> getString() const;

    bool asBool(bool def = false) const { return getBool().value_or(def); }
    double asNumber(double def = 0) const { return getNumber().value_or(def); }
    std::string asString(std::string_view def = {}) const;

    const Array* asArray() const { return std::get_if<Array>(&m_v); }
    const Object* asObject() const { return std::get_if<Object>(&m_v); }

    // Ghi: nếu Value đang null thì tự chuyển thành object/array.
    Value& set(std::string_view key, Value v);
    Value& push(Value v);

private:
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> m_v;
};

Result<Value> parse(std::string_view text);

// indent < 0: một dòng, không khoảng trắng (dùng cho JSONL).
std::string dump(const Value& v, int indent = -1);

} // namespace aum::json
