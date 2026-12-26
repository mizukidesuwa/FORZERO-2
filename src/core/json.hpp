#pragma once

#include <cstddef>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace forzero {

struct JsonValue {
    using Array = std::vector<JsonValue>;
    using Object = std::vector<std::pair<std::string, JsonValue>>;

    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool bool_val = false;
    double num_val = 0.0;
    std::string str_val;
    Array arr_val;
    Object obj_val;

    JsonValue() = default;
    static JsonValue make_null() { return JsonValue{}; }
    static JsonValue make_bool(bool b) {
        JsonValue v;
        v.type = Type::Bool;
        v.bool_val = b;
        return v;
    }
    static JsonValue make_number(double n) {
        JsonValue v;
        v.type = Type::Number;
        v.num_val = (n == 0.0 ? 0.0 : n);
        return v;
    }
    static JsonValue make_string(std::string s) {
        JsonValue v;
        v.type = Type::String;
        v.str_val = std::move(s);
        return v;
    }
    static JsonValue make_array(Array a = {}) {
        JsonValue v;
        v.type = Type::Array;
        v.arr_val = std::move(a);
        return v;
    }
    static JsonValue make_object(Object o = {}) {
        JsonValue v;
        v.type = Type::Object;
        v.obj_val = std::move(o);
        return v;
    }

    bool is_null() const { return type == Type::Null; }
    bool is_bool() const { return type == Type::Bool; }
    bool is_number() const { return type == Type::Number; }
    bool is_string() const { return type == Type::String; }
    bool is_array() const { return type == Type::Array; }
    bool is_object() const { return type == Type::Object; }

    bool as_bool() const;
    double as_number() const;
    int as_int() const;
    const std::string& as_string() const;
    const Array& as_array() const;
    const Object& as_object() const;

    const JsonValue* find(std::string_view key) const;
    const JsonValue& at(std::string_view key) const;
    bool has(std::string_view key) const { return find(key) != nullptr; }

    double number_or(std::string_view key, double fallback) const;
    bool bool_or(std::string_view key, bool fallback) const;
    std::string string_or(std::string_view key, const std::string& fallback) const;

    void set(std::string key, JsonValue val);
};

JsonValue parse_json(std::string_view text);
JsonValue parse_json_file(const std::string& path);
std::vector<JsonValue> parse_jsonl_file(const std::string& path);
void for_each_jsonl_line(const std::string& path, const std::function<void(JsonValue&&, std::size_t)>& fn);
// Escaped string contents for writers which already emit the enclosing quotes.
std::string json_escape(std::string_view text);
std::string to_json_string(const JsonValue& value);

} // namespace forzero
