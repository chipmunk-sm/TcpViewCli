#pragma once

#include <map>
#include <string>
#include <vector>

namespace tcpview {

class JsonValue {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    JsonValue() = default;
    static JsonValue makeBool(bool value);
    static JsonValue makeNumber(double value);
    static JsonValue makeString(std::string value);
    static JsonValue makeArray();
    static JsonValue makeObject();

    Type type() const { return m_type; }
    bool isObject() const { return m_type == Type::Object; }
    bool isArray() const { return m_type == Type::Array; }
    bool isString() const { return m_type == Type::String; }
    bool isNumber() const { return m_type == Type::Number; }
    bool isBool() const { return m_type == Type::Bool; }

    bool asBool(bool fallback = false) const;
    double asNumber(double fallback = 0) const;
    const std::string &asString() const { return m_string; }
    const std::vector<JsonValue> &items() const { return m_array; }
    const std::vector<std::pair<std::string, JsonValue>> &members() const { return m_object; }

    const JsonValue *find(const std::string &key) const;
    JsonValue &set(const std::string &key, JsonValue value);
    JsonValue &push(JsonValue value);

    std::string dump(int indent = 2) const;

private:
    void dumpTo(std::string &out, int indent, int level) const;

    Type m_type = Type::Null;
    bool m_bool = false;
    double m_number = 0;
    std::string m_string;
    std::vector<JsonValue> m_array;
    std::vector<std::pair<std::string, JsonValue>> m_object;
};

bool parseJson(const std::string &text, JsonValue &value, std::string &error);
std::string jsonEscape(const std::string &text);

}
