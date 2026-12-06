#include "core/jsonc.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace sourcesystem
{

std::string ToLowerAscii(std::string_view s)
{
    std::string out(s);
    for (char& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string TrimAscii(std::string_view s)
{
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
        ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
        --end;
    return std::string(s.substr(start, end - start));
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}

bool StartsWithIgnoreCase(std::string_view s, std::string_view prefix)
{
    if (s.size() < prefix.size())
        return false;
    return EqualsIgnoreCase(s.substr(0, prefix.size()), prefix);
}

bool EndsWithIgnoreCase(std::string_view s, std::string_view suffix)
{
    if (s.size() < suffix.size())
        return false;
    return EqualsIgnoreCase(s.substr(s.size() - suffix.size()), suffix);
}

const JsonValue* JsonValue::Find(std::string_view key) const
{
    if (m_type != Type::Object)
        return nullptr;
    for (const auto& kv : m_object)
    {
        if (kv.first == key)
            return &kv.second;
    }
    return nullptr;
}

const JsonValue* JsonValue::FindCI(std::string_view key) const
{
    if (m_type != Type::Object)
        return nullptr;
    for (const auto& kv : m_object)
    {
        if (EqualsIgnoreCase(kv.first, key))
            return &kv.second;
    }
    return nullptr;
}

void JsonValue::Set(std::string key, JsonValue val)
{
    if (m_type != Type::Object)
    {
        m_type = Type::Object;
        m_object.clear();
    }
    for (auto& kv : m_object)
    {
        if (kv.first == key)
        {
            kv.second = std::move(val);
            return;
        }
    }
    m_object.emplace_back(std::move(key), std::move(val));
}

void JsonValue::Push(JsonValue val)
{
    if (m_type != Type::Array)
    {
        m_type = Type::Array;
        m_array.clear();
    }
    m_array.push_back(std::move(val));
}

std::string StripJsoncCommentsAndTrailingCommas(std::string_view input)
{
    // Strip UTF-8 BOM if present
    if (input.size() >= 3 &&
        static_cast<unsigned char>(input[0]) == 0xEF &&
        static_cast<unsigned char>(input[1]) == 0xBB &&
        static_cast<unsigned char>(input[2]) == 0xBF)
    {
        input.remove_prefix(3);
    }

    std::string noComments;
    noComments.reserve(input.size());

    bool inString = false;
    bool escaped = false;
    for (size_t i = 0; i < input.size(); ++i)
    {
        char c = input[i];
        if (inString)
        {
            noComments.push_back(c);
            if (escaped)
            {
                escaped = false;
            }
            else if (c == '\\')
            {
                escaped = true;
            }
            else if (c == '"')
            {
                inString = false;
            }
            continue;
        }

        if (c == '"')
        {
            inString = true;
            noComments.push_back(c);
            continue;
        }

        if (c == '/' && i + 1 < input.size())
        {
            if (input[i + 1] == '/')
            {
                i += 2;
                while (i < input.size() && input[i] != '\n' && input[i] != '\r')
                    ++i;
                if (i < input.size())
                    noComments.push_back(input[i]);
                continue;
            }
            if (input[i + 1] == '*')
            {
                i += 2;
                while (i + 1 < input.size() && !(input[i] == '*' && input[i + 1] == '/'))
                {
                    if (input[i] == '\n')
                        noComments.push_back('\n');
                    ++i;
                }
                if (i + 1 < input.size())
                    ++i;
                continue;
            }
        }

        noComments.push_back(c);
    }

    // Remove trailing commas before ']' or '}'
    std::string result;
    result.reserve(noComments.size());
    inString = false;
    escaped = false;
    for (size_t i = 0; i < noComments.size(); ++i)
    {
        char c = noComments[i];
        if (inString)
        {
            result.push_back(c);
            if (escaped)
                escaped = false;
            else if (c == '\\')
                escaped = true;
            else if (c == '"')
                inString = false;
            continue;
        }

        if (c == '"')
        {
            inString = true;
            result.push_back(c);
            continue;
        }

        if (c == ',')
        {
            size_t j = i + 1;
            while (j < noComments.size() && std::isspace(static_cast<unsigned char>(noComments[j])))
                ++j;
            if (j < noComments.size() && (noComments[j] == '}' || noComments[j] == ']'))
                continue;
        }

        result.push_back(c);
    }

    return result;
}

namespace
{

class Parser
{
public:
    explicit Parser(std::string_view src) : m_src(src) {}

    bool Parse(JsonValue& out, std::string& err)
    {
        SkipWs();
        if (!ParseValue(out, err))
            return false;
        SkipWs();
        if (m_pos != m_src.size())
        {
            err = "Unexpected trailing characters after JSON root";
            return false;
        }
        return true;
    }

private:
    void SkipWs()
    {
        while (m_pos < m_src.size() && std::isspace(static_cast<unsigned char>(m_src[m_pos])))
            ++m_pos;
    }

    bool ParseValue(JsonValue& out, std::string& err)
    {
        SkipWs();
        if (m_pos >= m_src.size())
        {
            err = "Unexpected end of JSON";
            return false;
        }

        char c = m_src[m_pos];
        if (c == '{')
            return ParseObject(out, err);
        if (c == '[')
            return ParseArray(out, err);
        if (c == '"')
        {
            std::string s;
            if (!ParseString(s, err))
                return false;
            out = JsonValue(std::move(s));
            return true;
        }
        if (c == 't')
        {
            if (m_src.substr(m_pos, 4) == "true")
            {
                m_pos += 4;
                out = JsonValue(true);
                return true;
            }
            err = "Invalid literal";
            return false;
        }
        if (c == 'f')
        {
            if (m_src.substr(m_pos, 5) == "false")
            {
                m_pos += 5;
                out = JsonValue(false);
                return true;
            }
            err = "Invalid literal";
            return false;
        }
        if (c == 'n')
        {
            if (m_src.substr(m_pos, 4) == "null")
            {
                m_pos += 4;
                out = JsonValue(nullptr);
                return true;
            }
            err = "Invalid literal";
            return false;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c)))
            return ParseNumber(out, err);

        err = std::string("Unexpected character: ") + c;
        return false;
    }

    bool ParseString(std::string& out, std::string& err)
    {
        if (m_pos >= m_src.size() || m_src[m_pos] != '"')
        {
            err = "Expected '\"'";
            return false;
        }
        ++m_pos;
        out.clear();
        while (m_pos < m_src.size())
        {
            char c = m_src[m_pos++];
            if (c == '"')
                return true;
            if (c == '\\')
            {
                if (m_pos >= m_src.size())
                {
                    err = "Unterminated escape";
                    return false;
                }
                char esc = m_src[m_pos++];
                switch (esc)
                {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u':
                    {
                        if (m_pos + 4 > m_src.size())
                        {
                            err = "Invalid unicode escape";
                            return false;
                        }
                        uint32_t cp = 0;
                        for (int i = 0; i < 4; ++i)
                        {
                            char h = m_src[m_pos++];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= static_cast<uint32_t>(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= static_cast<uint32_t>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= static_cast<uint32_t>(h - 'A' + 10);
                            else { err = "Invalid hex in unicode escape"; return false; }
                        }
                        if (cp <= 0x7F)
                        {
                            out.push_back(static_cast<char>(cp));
                        }
                        else if (cp <= 0x7FF)
                        {
                            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        }
                        else
                        {
                            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
                            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                        }
                        break;
                    }
                    default:
                        err = "Unknown escape sequence";
                        return false;
                }
            }
            else
            {
                out.push_back(c);
            }
        }
        err = "Unterminated string";
        return false;
    }

    bool ParseNumber(JsonValue& out, std::string& err)
    {
        size_t start = m_pos;
        if (m_src[m_pos] == '-')
            ++m_pos;
        if (m_pos >= m_src.size() || !std::isdigit(static_cast<unsigned char>(m_src[m_pos])))
        {
            err = "Invalid number";
            return false;
        }
        while (m_pos < m_src.size() && std::isdigit(static_cast<unsigned char>(m_src[m_pos])))
            ++m_pos;
        if (m_pos < m_src.size() && m_src[m_pos] == '.')
        {
            ++m_pos;
            if (m_pos >= m_src.size() || !std::isdigit(static_cast<unsigned char>(m_src[m_pos])))
            {
                err = "Invalid fraction in number";
                return false;
            }
            while (m_pos < m_src.size() && std::isdigit(static_cast<unsigned char>(m_src[m_pos])))
                ++m_pos;
        }
        if (m_pos < m_src.size() && (m_src[m_pos] == 'e' || m_src[m_pos] == 'E'))
        {
            ++m_pos;
            if (m_pos < m_src.size() && (m_src[m_pos] == '+' || m_src[m_pos] == '-'))
                ++m_pos;
            if (m_pos >= m_src.size() || !std::isdigit(static_cast<unsigned char>(m_src[m_pos])))
            {
                err = "Invalid exponent in number";
                return false;
            }
            while (m_pos < m_src.size() && std::isdigit(static_cast<unsigned char>(m_src[m_pos])))
                ++m_pos;
        }
        std::string numStr(m_src.substr(start, m_pos - start));
        char* endPtr = nullptr;
        double val = std::strtod(numStr.c_str(), &endPtr);
        if (endPtr != numStr.c_str() + numStr.size() || !std::isfinite(val))
        {
            err = "Number out of range";
            return false;
        }
        out = JsonValue(val);
        return true;
    }

    bool ParseArray(JsonValue& out, std::string& err)
    {
        ++m_pos; // '['
        JsonValue arr = JsonValue::MakeArray();
        SkipWs();
        if (m_pos < m_src.size() && m_src[m_pos] == ']')
        {
            ++m_pos;
            out = std::move(arr);
            return true;
        }

        while (true)
        {
            JsonValue elem;
            if (!ParseValue(elem, err))
                return false;
            arr.Push(std::move(elem));
            SkipWs();
            if (m_pos >= m_src.size())
            {
                err = "Unterminated array";
                return false;
            }
            if (m_src[m_pos] == ']')
            {
                ++m_pos;
                out = std::move(arr);
                return true;
            }
            if (m_src[m_pos] != ',')
            {
                err = "Expected ',' or ']' in array";
                return false;
            }
            ++m_pos;
        }
    }

    bool ParseObject(JsonValue& out, std::string& err)
    {
        ++m_pos; // '{'
        JsonValue obj = JsonValue::MakeObject();
        SkipWs();
        if (m_pos < m_src.size() && m_src[m_pos] == '}')
        {
            ++m_pos;
            out = std::move(obj);
            return true;
        }

        while (true)
        {
            SkipWs();
            std::string key;
            if (!ParseString(key, err))
                return false;
            SkipWs();
            if (m_pos >= m_src.size() || m_src[m_pos] != ':')
            {
                err = "Expected ':' after object key";
                return false;
            }
            ++m_pos;
            JsonValue val;
            if (!ParseValue(val, err))
                return false;
            obj.Set(std::move(key), std::move(val));
            SkipWs();
            if (m_pos >= m_src.size())
            {
                err = "Unterminated object";
                return false;
            }
            if (m_src[m_pos] == '}')
            {
                ++m_pos;
                out = std::move(obj);
                return true;
            }
            if (m_src[m_pos] != ',')
            {
                err = "Expected ',' or '}' in object";
                return false;
            }
            ++m_pos;
        }
    }

    std::string_view m_src;
    size_t m_pos = 0;
};

void WriteEscapedString(std::string& out, std::string_view s)
{
    out.push_back('"');
    for (unsigned char c : s)
    {
        switch (c)
        {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20)
                {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    out += buf;
                }
                else
                {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

void SerializeImpl(const JsonValue& v, std::string& out, int indentStep, int depth)
{
    switch (v.GetType())
    {
        case JsonValue::Type::Null:
            out += "null";
            break;
        case JsonValue::Type::Bool:
            out += v.AsBool() ? "true" : "false";
            break;
        case JsonValue::Type::Number:
        {
            double d = v.AsDouble();
            if (std::floor(d) == d && d >= -1e15 && d <= 1e15)
            {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.0f", d);
                out += buf;
            }
            else
            {
                char buf[48];
                std::snprintf(buf, sizeof(buf), "%.6g", d);
                out += buf;
            }
            break;
        }
        case JsonValue::Type::String:
            WriteEscapedString(out, v.AsString());
            break;
        case JsonValue::Type::Array:
        {
            const auto& arr = v.AsArray();
            if (arr.empty())
            {
                out += "[]";
                break;
            }
            out += "[\n";
            for (size_t i = 0; i < arr.size(); ++i)
            {
                out.append(static_cast<size_t>((depth + 1) * indentStep), ' ');
                SerializeImpl(arr[i], out, indentStep, depth + 1);
                if (i + 1 < arr.size())
                    out.push_back(',');
                out.push_back('\n');
            }
            out.append(static_cast<size_t>(depth * indentStep), ' ');
            out.push_back(']');
            break;
        }
        case JsonValue::Type::Object:
        {
            const auto& obj = v.AsObject();
            if (obj.empty())
            {
                out += "{}";
                break;
            }
            out += "{\n";
            for (size_t i = 0; i < obj.size(); ++i)
            {
                out.append(static_cast<size_t>((depth + 1) * indentStep), ' ');
                WriteEscapedString(out, obj[i].first);
                out += ": ";
                SerializeImpl(obj[i].second, out, indentStep, depth + 1);
                if (i + 1 < obj.size())
                    out.push_back(',');
                out.push_back('\n');
            }
            out.append(static_cast<size_t>(depth * indentStep), ' ');
            out.push_back('}');
            break;
        }
    }
}

} // namespace

bool ParseJsonc(std::string_view input, JsonValue& outValue, std::string& outError)
{
    std::string clean = StripJsoncCommentsAndTrailingCommas(input);
    Parser p(clean);
    return p.Parse(outValue, outError);
}

std::string SerializeJson(const JsonValue& value, int indentStep)
{
    std::string out;
    SerializeImpl(value, out, indentStep, 0);
    out.push_back('\n');
    return out;
}

bool IsResetToken(const JsonValue& value)
{
    if (value.IsNull())
        return true;
    if (!value.IsString())
        return false;
    std::string t = ToLowerAscii(TrimAscii(value.AsString()));
    return t == "default" || t == "none" || t == "reset" || t == "null";
}

} // namespace sourcesystem
