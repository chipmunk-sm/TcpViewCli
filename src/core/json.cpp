#include "core/json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace tcpview {

JsonValue JsonValue::makeBool(bool value)
{
    JsonValue v;
    v.m_type = Type::Bool;
    v.m_bool = value;
    return v;
}

JsonValue JsonValue::makeNumber(double value)
{
    JsonValue v;
    v.m_type = Type::Number;
    v.m_number = value;
    return v;
}

JsonValue JsonValue::makeString(std::string value)
{
    JsonValue v;
    v.m_type = Type::String;
    v.m_string = std::move(value);
    return v;
}

JsonValue JsonValue::makeArray()
{
    JsonValue v;
    v.m_type = Type::Array;
    return v;
}

JsonValue JsonValue::makeObject()
{
    JsonValue v;
    v.m_type = Type::Object;
    return v;
}

bool JsonValue::asBool(bool fallback) const
{
    return m_type == Type::Bool ? m_bool : fallback;
}

double JsonValue::asNumber(double fallback) const
{
    return m_type == Type::Number ? m_number : fallback;
}

const JsonValue *JsonValue::find(const std::string &key) const
{
    if (m_type != Type::Object)
        return nullptr;
    for (const auto &member : m_object) {
        if (member.first == key)
            return &member.second;
    }
    return nullptr;
}

JsonValue &JsonValue::set(const std::string &key, JsonValue value)
{
    m_type = Type::Object;
    for (auto &member : m_object) {
        if (member.first == key) {
            member.second = std::move(value);
            return member.second;
        }
    }
    m_object.emplace_back(key, std::move(value));
    return m_object.back().second;
}

JsonValue &JsonValue::push(JsonValue value)
{
    m_type = Type::Array;
    m_array.push_back(std::move(value));
    return m_array.back();
}

std::string jsonEscape(const std::string &text)
{
    std::string out;
    out.reserve(text.size() + 2);
    out.push_back('"');
    for (unsigned char c : text) {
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
                char buffer[8];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
                out += buffer;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    out.push_back('"');
    return out;
}

std::string JsonValue::dump(int indent) const
{
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

void JsonValue::dumpTo(std::string &out, int indent, int level) const
{
    auto newline = [&](int depth) {
        if (indent <= 0)
            return;
        out.push_back('\n');
        out.append(static_cast<size_t>(indent * depth), ' ');
    };

    switch (m_type) {
    case Type::Null:
        out += "null";
        break;
    case Type::Bool:
        out += m_bool ? "true" : "false";
        break;
    case Type::Number: {
        char buffer[32];
        if (std::isfinite(m_number) && m_number == std::floor(m_number) && std::fabs(m_number) < 1e15)
            std::snprintf(buffer, sizeof(buffer), "%lld", static_cast<long long>(m_number));
        else if (std::isfinite(m_number))
            std::snprintf(buffer, sizeof(buffer), "%.17g", m_number);
        else
            std::snprintf(buffer, sizeof(buffer), "null");
        out += buffer;
        break;
    }
    case Type::String:
        out += jsonEscape(m_string);
        break;
    case Type::Array:
        if (m_array.empty()) {
            out += "[]";
            break;
        }
        out.push_back('[');
        for (size_t i = 0; i < m_array.size(); ++i) {
            if (i)
                out.push_back(',');
            newline(level + 1);
            m_array[i].dumpTo(out, indent, level + 1);
        }
        newline(level);
        out.push_back(']');
        break;
    case Type::Object:
        if (m_object.empty()) {
            out += "{}";
            break;
        }
        out.push_back('{');
        for (size_t i = 0; i < m_object.size(); ++i) {
            if (i)
                out.push_back(',');
            newline(level + 1);
            out += jsonEscape(m_object[i].first);
            out += indent > 0 ? ": " : ":";
            m_object[i].second.dumpTo(out, indent, level + 1);
        }
        newline(level);
        out.push_back('}');
        break;
    }
}

namespace {

class Parser {
public:
    explicit Parser(const std::string &text)
        : m_text(text)
    {
    }

    bool parse(JsonValue &value, std::string &error)
    {
        skipSpace();
        if (!parseValue(value, 0)) {
            error = m_error + " at offset " + std::to_string(m_pos);
            return false;
        }
        skipSpace();
        if (m_pos != m_text.size()) {
            error = "unexpected trailing data at offset " + std::to_string(m_pos);
            return false;
        }
        return true;
    }

private:
    void skipSpace()
    {
        while (m_pos < m_text.size() &&
               (m_text[m_pos] == ' ' || m_text[m_pos] == '\t' || m_text[m_pos] == '\n' || m_text[m_pos] == '\r'))
            ++m_pos;
    }

    bool fail(const char *message)
    {
        m_error = message;
        return false;
    }

    bool literal(const char *word)
    {
        size_t i = 0;
        for (; word[i]; ++i) {
            if (m_pos + i >= m_text.size() || m_text[m_pos + i] != word[i])
                return false;
        }
        m_pos += i;
        return true;
    }

    bool parseValue(JsonValue &value, int depth)
    {
        if (depth > 64)
            return fail("nesting too deep");
        if (m_pos >= m_text.size())
            return fail("unexpected end of input");
        char c = m_text[m_pos];
        if (c == '{')
            return parseObject(value, depth);
        if (c == '[')
            return parseArray(value, depth);
        if (c == '"') {
            std::string s;
            if (!parseString(s))
                return false;
            value = JsonValue::makeString(std::move(s));
            return true;
        }
        if (literal("true")) {
            value = JsonValue::makeBool(true);
            return true;
        }
        if (literal("false")) {
            value = JsonValue::makeBool(false);
            return true;
        }
        if (literal("null")) {
            value = JsonValue();
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9'))
            return parseNumber(value);
        return fail("unexpected character");
    }

    bool parseNumber(JsonValue &value)
    {
        const char *begin = m_text.c_str() + m_pos;
        char *end = nullptr;
        double number = std::strtod(begin, &end);
        if (end == begin)
            return fail("invalid number");
        m_pos += static_cast<size_t>(end - begin);
        value = JsonValue::makeNumber(number);
        return true;
    }

    static void appendUtf8(std::string &out, unsigned int cp)
    {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseHex4(unsigned int &cp)
    {
        if (m_pos + 4 > m_text.size())
            return fail("invalid unicode escape");
        cp = 0;
        for (int i = 0; i < 4; ++i) {
            char h = m_text[m_pos++];
            cp <<= 4;
            if (h >= '0' && h <= '9')
                cp |= static_cast<unsigned int>(h - '0');
            else if (h >= 'a' && h <= 'f')
                cp |= static_cast<unsigned int>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F')
                cp |= static_cast<unsigned int>(h - 'A' + 10);
            else
                return fail("invalid unicode escape");
        }
        return true;
    }

    bool parseString(std::string &out)
    {
        ++m_pos;
        while (m_pos < m_text.size()) {
            char c = m_text[m_pos++];
            if (c == '"')
                return true;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (m_pos >= m_text.size())
                break;
            char e = m_text[m_pos++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                unsigned int cp = 0;
                if (!parseHex4(cp))
                    return false;
                if (cp >= 0xDC00 && cp <= 0xDFFF)
                    return fail("unpaired surrogate");
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (m_pos + 6 > m_text.size() || m_text[m_pos] != '\\' || m_text[m_pos + 1] != 'u')
                        return fail("unpaired surrogate");
                    m_pos += 2;
                    unsigned int low = 0;
                    if (!parseHex4(low))
                        return false;
                    if (low < 0xDC00 || low > 0xDFFF)
                        return fail("unpaired surrogate");
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                }
                appendUtf8(out, cp);
                break;
            }
            default:
                return fail("invalid escape");
            }
        }
        return fail("unterminated string");
    }

    bool parseArray(JsonValue &value, int depth)
    {
        ++m_pos;
        value = JsonValue::makeArray();
        skipSpace();
        if (m_pos < m_text.size() && m_text[m_pos] == ']') {
            ++m_pos;
            return true;
        }
        while (true) {
            skipSpace();
            JsonValue item;
            if (!parseValue(item, depth + 1))
                return false;
            value.push(std::move(item));
            skipSpace();
            if (m_pos >= m_text.size())
                return fail("unterminated array");
            char c = m_text[m_pos++];
            if (c == ']')
                return true;
            if (c != ',')
                return fail("expected ',' or ']'");
        }
    }

    bool parseObject(JsonValue &value, int depth)
    {
        ++m_pos;
        value = JsonValue::makeObject();
        skipSpace();
        if (m_pos < m_text.size() && m_text[m_pos] == '}') {
            ++m_pos;
            return true;
        }
        while (true) {
            skipSpace();
            if (m_pos >= m_text.size() || m_text[m_pos] != '"')
                return fail("expected string key");
            std::string key;
            if (!parseString(key))
                return false;
            skipSpace();
            if (m_pos >= m_text.size() || m_text[m_pos] != ':')
                return fail("expected ':'");
            ++m_pos;
            skipSpace();
            JsonValue item;
            if (!parseValue(item, depth + 1))
                return false;
            value.set(key, std::move(item));
            skipSpace();
            if (m_pos >= m_text.size())
                return fail("unterminated object");
            char c = m_text[m_pos++];
            if (c == '}')
                return true;
            if (c != ',')
                return fail("expected ',' or '}'");
        }
    }

    const std::string &m_text;
    size_t m_pos = 0;
    std::string m_error;
};

}

bool parseJson(const std::string &text, JsonValue &value, std::string &error)
{
    Parser parser(text);
    return parser.parse(value, error);
}

}
