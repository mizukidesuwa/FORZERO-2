#include "core/json.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>

namespace forzero {

bool JsonValue::as_bool() const {
    if (type != Type::Bool) throw std::runtime_error("JsonValue is not a bool");
    return bool_val;
}

double JsonValue::as_number() const {
    if (type != Type::Number) throw std::runtime_error("JsonValue is not a number");
    return num_val;
}

int JsonValue::as_int() const {
    const double n=as_number();
    if (!(n>=std::numeric_limits<int>::min() && n<=std::numeric_limits<int>::max()) || n!=std::trunc(n))
        throw std::runtime_error("Expected an integer in range");
    return static_cast<int>(n);
}

const std::string& JsonValue::as_string() const {
    if (type != Type::String) throw std::runtime_error("JsonValue is not a string");
    return str_val;
}

const JsonValue::Array& JsonValue::as_array() const {
    if (type != Type::Array) throw std::runtime_error("JsonValue is not an array");
    return arr_val;
}

const JsonValue::Object& JsonValue::as_object() const {
    if (type != Type::Object) throw std::runtime_error("JsonValue is not an object");
    return obj_val;
}

const JsonValue* JsonValue::find(std::string_view key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& kv : obj_val) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

const JsonValue& JsonValue::at(std::string_view key) const {
    const JsonValue* v = find(key);
    if (!v) throw std::runtime_error("Missing JSON key: " + std::string(key));
    return *v;
}

double JsonValue::number_or(std::string_view key, double fallback) const {
    const JsonValue* v = find(key);
    return (v && v->is_number()) ? v->num_val : fallback;
}

bool JsonValue::bool_or(std::string_view key, bool fallback) const {
    const JsonValue* v = find(key);
    return (v && v->is_bool()) ? v->bool_val : fallback;
}

std::string JsonValue::string_or(std::string_view key, const std::string& fallback) const {
    const JsonValue* v = find(key);
    return (v && v->is_string()) ? v->str_val : fallback;
}

void JsonValue::set(std::string key, JsonValue val) {
    if (type != Type::Object) {
        type = Type::Object;
        obj_val.clear();
    }
    for (auto& kv : obj_val) {
        if (kv.first == key) {
            kv.second = std::move(val);
            return;
        }
    }
    obj_val.emplace_back(std::move(key), std::move(val));
}

namespace {

class Parser {
public:
    explicit Parser(std::string_view s) : s_(s) {}

    JsonValue parse() {
        skip_ws();
        JsonValue v = parse_value();
        skip_ws();
        if (pos_ != s_.size()) {
            throw std::runtime_error("Unexpected trailing characters in JSON");
        }
        return v;
    }

private:
    static constexpr int kMaxDepth = 256;
    std::string_view s_;
    std::size_t pos_ = 0;
    int depth_ = 0;

    void skip_ws() {
        while (pos_ < s_.size()) {
            char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    char peek() const {
        if (pos_ >= s_.size()) throw std::runtime_error("Unexpected end of JSON");
        return s_[pos_];
    }

    JsonValue parse_value() {
        skip_ws();
        char c = peek();
        if (c == 'n') return parse_null();
        if (c == 't' || c == 'f') return parse_bool();
        if (c == '"') return JsonValue::make_string(parse_string());
        if (c == '[') return parse_array();
        if (c == '{') return parse_object();
        if (c == '-' || (c >= '0' && c <= '9')) return parse_number();
        throw std::runtime_error(std::string("Unexpected JSON token: ") + c);
    }

    JsonValue parse_null() {
        if (s_.substr(pos_, 4) != "null") throw std::runtime_error("Invalid null token");
        pos_ += 4;
        return JsonValue::make_null();
    }

    JsonValue parse_bool() {
        if (s_.substr(pos_, 4) == "true") {
            pos_ += 4;
            return JsonValue::make_bool(true);
        }
        if (s_.substr(pos_, 5) == "false") {
            pos_ += 5;
            return JsonValue::make_bool(false);
        }
        throw std::runtime_error("Invalid bool token");
    }

    static void append_utf8(std::string& out, unsigned int cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    unsigned int parse_hex4() {
        if (pos_ + 4 > s_.size()) throw std::runtime_error("Incomplete \\u escape");
        unsigned int val = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= static_cast<unsigned int>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<unsigned int>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= static_cast<unsigned int>(c - 'A' + 10);
            else throw std::runtime_error("Invalid hex digit in \\u escape");
        }
        return val;
    }

    std::string parse_string() {
        if (peek() != '"') throw std::runtime_error("Expected '\"'");
        ++pos_;
        std::string out;
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (pos_ >= s_.size()) throw std::runtime_error("Unterminated escape");
                char e = s_[pos_++];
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
                        unsigned int cp = parse_hex4();
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 2 <= s_.size() &&
                            s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            unsigned int low = parse_hex4();
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                                append_utf8(out, cp);
                            } else {
                                append_utf8(out, cp);
                                append_utf8(out, low);
                            }
                        } else {
                            append_utf8(out, cp);
                        }
                        break;
                    }
                    default:
                        throw std::runtime_error("Unknown JSON escape");
                }
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("Unterminated JSON string");
    }

    JsonValue parse_number() {
        const std::size_t start_pos = pos_;
        if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
        if (pos_ >= s_.size()) throw std::runtime_error("Invalid JSON number");
        if (s_[pos_] == '0') {
            ++pos_;
            if (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
                throw std::runtime_error("Leading zero in JSON number");
            }
        } else if (s_[pos_] >= '1' && s_[pos_] <= '9') {
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        } else {
            throw std::runtime_error("Invalid JSON number");
        }
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                throw std::runtime_error("Invalid fraction in JSON number");
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                throw std::runtime_error("Invalid exponent in JSON number");
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }

        double val = 0.0;
#if !defined(__APPLE__) && defined(__cpp_lib_to_chars)
        const char* first = s_.data() + start_pos;
        const char* last = s_.data() + pos_;
        auto res = std::from_chars(first, last, val);
        if (res.ec != std::errc{} || res.ptr != last || !std::isfinite(val)) {
            throw std::runtime_error("Invalid JSON number value");
        }
#else
        std::string token(s_.substr(start_pos, pos_ - start_pos));
        char* end_ptr = nullptr;
        val = std::strtod(token.c_str(), &end_ptr);
        if (end_ptr != token.c_str() + token.size() || !std::isfinite(val)) {
            throw std::runtime_error("Invalid JSON number value");
        }
#endif
        return JsonValue::make_number(val);
    }

    JsonValue parse_array() {
        if (++depth_ > kMaxDepth) throw std::runtime_error("JSON nesting depth exceeded");
        ++pos_; // '['
        JsonValue::Array arr;
        skip_ws();
        if (peek() == ']') {
            ++pos_;
            --depth_;
            return JsonValue::make_array(std::move(arr));
        }
        while (true) {
            arr.push_back(parse_value());
            skip_ws();
            char c = peek();
            if (c == ']') {
                ++pos_;
                break;
            }
            if (c != ',') throw std::runtime_error("Expected ',' or ']' in array");
            ++pos_;
        }
        --depth_;
        return JsonValue::make_array(std::move(arr));
    }

    JsonValue parse_object() {
        if (++depth_ > kMaxDepth) throw std::runtime_error("JSON nesting depth exceeded");
        ++pos_; // '{'
        JsonValue::Object obj;
        skip_ws();
        if (peek() == '}') {
            ++pos_;
            --depth_;
            return JsonValue::make_object(std::move(obj));
        }
        while (true) {
            skip_ws();
            std::string key = parse_string();
            skip_ws();
            if (peek() != ':') throw std::runtime_error("Expected ':' in object");
            ++pos_;
            JsonValue val = parse_value();
            obj.emplace_back(std::move(key), std::move(val));
            skip_ws();
            char c = peek();
            if (c == '}') {
                ++pos_;
                break;
            }
            if (c != ',') throw std::runtime_error("Expected ',' or '}' in object");
            ++pos_;
        }
        --depth_;
        return JsonValue::make_object(std::move(obj));
    }
};

void append_escaped(std::string_view s, std::string& out) {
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
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
}

void escape_string(const std::string& s, std::string& out) {
    out.push_back('"');
    append_escaped(s, out);
    out.push_back('"');
}

void write_json(const JsonValue& v, std::string& out) {
    switch (v.type) {
        case JsonValue::Type::Null:
            out += "null";
            break;
        case JsonValue::Type::Bool:
            out += (v.bool_val ? "true" : "false");
            break;
        case JsonValue::Type::Number: {
            double n = (v.num_val == 0.0 ? 0.0 : v.num_val);
            if (!std::isfinite(n)) {
                out += "null";
            } else {
                char buf[64];
                // libc++ can format floating point values before implementing
                // all from_chars overloads. Its feature macro may still be absent.
                // Use the same shortest spelling for skins, shares and saved data.
                const auto res=std::to_chars(buf,buf+sizeof(buf),n,std::chars_format::general);
                if(res.ec!=std::errc{}) throw std::runtime_error("Cannot write JSON number");
                out.append(buf,res.ptr);
            }
            break;
        }
        case JsonValue::Type::String:
            escape_string(v.str_val, out);
            break;
        case JsonValue::Type::Array:
            out.push_back('[');
            for (std::size_t i = 0; i < v.arr_val.size(); ++i) {
                if (i > 0) out.push_back(',');
                write_json(v.arr_val[i], out);
            }
            out.push_back(']');
            break;
        case JsonValue::Type::Object:
            out.push_back('{');
            for (std::size_t i = 0; i < v.obj_val.size(); ++i) {
                if (i > 0) out.push_back(',');
                escape_string(v.obj_val[i].first, out);
                out.push_back(':');
                write_json(v.obj_val[i].second, out);
            }
            out.push_back('}');
            break;
    }
}

} // namespace

JsonValue parse_json(std::string_view text) {
    Parser p(text);
    return p.parse();
}

JsonValue parse_json_file(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) throw std::runtime_error("Failed to open JSON file: " + path);
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return parse_json(ss.str());
}

void for_each_jsonl_line(const std::string& path, const std::function<void(JsonValue&&, std::size_t)>& fn) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) throw std::runtime_error("Failed to open JSONL file: " + path);
    std::string line;
    std::size_t index = 0;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        fn(parse_json(line), index++);
    }
}

std::vector<JsonValue> parse_jsonl_file(const std::string& path) {
    std::vector<JsonValue> rows;
    for_each_jsonl_line(path, [&](JsonValue&& val, std::size_t) {
        rows.push_back(std::move(val));
    });
    return rows;
}

std::string json_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    append_escaped(text, out);
    return out;
}

std::string to_json_string(const JsonValue& value) {
    std::string out;
    write_json(value, out);
    return out;
}

} // namespace forzero
