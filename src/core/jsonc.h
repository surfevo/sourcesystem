#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace sourcesystem
{

class JsonValue
{
public:
    enum class Type
    {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object
    };

    using ArrayType = std::vector<JsonValue>;
    using ObjectType = std::vector<std::pair<std::string, JsonValue>>;

    JsonValue() = default;
    explicit JsonValue(std::nullptr_t) : m_type(Type::Null) {}
    explicit JsonValue(bool b) : m_type(Type::Bool), m_bool(b) {}
    explicit JsonValue(double n) : m_type(Type::Number), m_number(n) {}
    explicit JsonValue(int64_t n) : m_type(Type::Number), m_number(static_cast<double>(n)) {}
    explicit JsonValue(std::string s) : m_type(Type::String), m_string(std::move(s)) {}
    explicit JsonValue(ArrayType a) : m_type(Type::Array), m_array(std::move(a)) {}
    explicit JsonValue(ObjectType o) : m_type(Type::Object), m_object(std::move(o)) {}

    static JsonValue MakeObject() { return JsonValue(ObjectType{}); }
    static JsonValue MakeArray() { return JsonValue(ArrayType{}); }

    Type GetType() const { return m_type; }
    bool IsNull() const { return m_type == Type::Null; }
    bool IsBool() const { return m_type == Type::Bool; }
    bool IsNumber() const { return m_type == Type::Number; }
    bool IsString() const { return m_type == Type::String; }
    bool IsArray() const { return m_type == Type::Array; }
    bool IsObject() const { return m_type == Type::Object; }

    bool AsBool(bool fallback = false) const { return m_type == Type::Bool ? m_bool : fallback; }
    double AsDouble(double fallback = 0.0) const { return m_type == Type::Number ? m_number : fallback; }
    int AsInt(int fallback = 0) const { return m_type == Type::Number ? static_cast<int>(m_number) : fallback; }
    const std::string& AsString() const { return m_string; }
    const ArrayType& AsArray() const { return m_array; }
    ArrayType& AsArrayMut() { return m_array; }
    const ObjectType& AsObject() const { return m_object; }
    ObjectType& AsObjectMut() { return m_object; }

    const JsonValue* Find(std::string_view key) const;
    const JsonValue* FindCI(std::string_view key) const;
    void Set(std::string key, JsonValue val);
    void Push(JsonValue val);

private:
    Type m_type = Type::Null;
    bool m_bool = false;
    double m_number = 0.0;
    std::string m_string;
    ArrayType m_array;
    ObjectType m_object;
};

std::string StripJsoncCommentsAndTrailingCommas(std::string_view input);
bool ParseJsonc(std::string_view input, JsonValue& outValue, std::string& outError);
std::string SerializeJson(const JsonValue& value, int indentStep = 2);

bool IsResetToken(const JsonValue& value);
std::string ToLowerAscii(std::string_view s);
std::string TrimAscii(std::string_view s);
bool EqualsIgnoreCase(std::string_view a, std::string_view b);
bool StartsWithIgnoreCase(std::string_view s, std::string_view prefix);
bool EndsWithIgnoreCase(std::string_view s, std::string_view suffix);

} // namespace sourcesystem
