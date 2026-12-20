#pragma once
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace json_mini {

struct Value {
    enum class Type { Null, Bool, Int, Double, String, Array, Object };

    Type type = Type::Null;
    bool b = false;
    int64_t i = 0;
    double d = 0.0;
    std::string s;
    std::vector<Value> arr;
    std::map<std::string, Value> obj;

    Value() = default;
    static Value Null() { return Value(); }
    static Value Bool(bool v) { Value x; x.type = Type::Bool; x.b = v; return x; }
    static Value Int(int64_t v) { Value x; x.type = Type::Int; x.i = v; x.d = (double)v; return x; }
    static Value Double(double v) { Value x; x.type = Type::Double; x.d = v; x.i = (int64_t)v; return x; }
    static Value String(std::string v) { Value x; x.type = Type::String; x.s = std::move(v); return x; }
    static Value Array() { Value x; x.type = Type::Array; return x; }
    static Value Object() { Value x; x.type = Type::Object; return x; }

    bool is_null() const { return type == Type::Null; }
    bool is_bool() const { return type == Type::Bool; }
    bool is_int() const { return type == Type::Int; }
    bool is_number() const { return type == Type::Int || type == Type::Double; }
    bool is_string() const { return type == Type::String; }
    bool is_array() const { return type == Type::Array; }
    bool is_object() const { return type == Type::Object; }

    int64_t as_int(int64_t def = 0) const {
        if (type == Type::Int) return i;
        if (type == Type::Double) return (int64_t)d;
        return def;
    }
    double as_double(double def = 0.0) const {
        if (type == Type::Double) return d;
        if (type == Type::Int) return (double)i;
        return def;
    }
    bool as_bool(bool def = false) const {
        return type == Type::Bool ? b : def;
    }
    std::string as_string(const std::string& def = "") const {
        return type == Type::String ? s : def;
    }

    const Value* get(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        auto it = obj.find(key);
        return it == obj.end() ? nullptr : &it->second;
    }
};

class Parser {
    const char* p_;
    const char* end_;

    void skip_ws() {
        while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n')) ++p_;
    }

    bool parse_string_raw(std::string& out) {
        if (p_ >= end_ || *p_ != '"') return false;
        ++p_;
        out.clear();
        while (p_ < end_) {
            char c = *p_++;
            if (c == '"') return true;
            if (c == '\\') {
                if (p_ >= end_) return false;
                char esc = *p_++;
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (p_ + 4 > end_) return false;
                        unsigned cp = 0;
                        for (int k = 0; k < 4; ++k) {
                            char h = p_[k];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                            else return false;
                        }
                        p_ += 4;
                        if (cp < 0x80) {
                            out.push_back((char)cp);
                        } else if (cp < 0x800) {
                            out.push_back((char)(0xC0 | (cp >> 6)));
                            out.push_back((char)(0x80 | (cp & 0x3F)));
                        } else {
                            out.push_back((char)(0xE0 | (cp >> 12)));
                            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
                            out.push_back((char)(0x80 | (cp & 0x3F)));
                        }
                        break;
                    }
                    default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_value(Value& out, int depth) {
        if (depth > 64) return false;
        skip_ws();
        if (p_ >= end_) return false;
        char c = *p_;
        if (c == '{') {
            ++p_;
            out = Value::Object();
            skip_ws();
            if (p_ < end_ && *p_ == '}') { ++p_; return true; }
            while (p_ < end_) {
                skip_ws();
                std::string k;
                if (!parse_string_raw(k)) return false;
                skip_ws();
                if (p_ >= end_ || *p_ != ':') return false;
                ++p_;
                Value v;
                if (!parse_value(v, depth + 1)) return false;
                out.obj.emplace(std::move(k), std::move(v));
                skip_ws();
                if (p_ < end_ && *p_ == ',') { ++p_; continue; }
                if (p_ < end_ && *p_ == '}') { ++p_; return true; }
                return false;
            }
            return false;
        }
        if (c == '[') {
            ++p_;
            out = Value::Array();
            skip_ws();
            if (p_ < end_ && *p_ == ']') { ++p_; return true; }
            while (p_ < end_) {
                Value elem;
                if (!parse_value(elem, depth + 1)) return false;
                out.arr.push_back(std::move(elem));
                skip_ws();
                if (p_ < end_ && *p_ == ',') { ++p_; continue; }
                if (p_ < end_ && *p_ == ']') { ++p_; return true; }
                return false;
            }
            return false;
        }
        if (c == '"') {
            std::string s;
            if (!parse_string_raw(s)) return false;
            out = Value::String(std::move(s));
            return true;
        }
        if (c == 't' && p_ + 4 <= end_ && p_[1] == 'r' && p_[2] == 'u' && p_[3] == 'e') {
            p_ += 4;
            out = Value::Bool(true);
            return true;
        }
        if (c == 'f' && p_ + 5 <= end_ && p_[1] == 'a' && p_[2] == 'l' && p_[3] == 's' && p_[4] == 'e') {
            p_ += 5;
            out = Value::Bool(false);
            return true;
        }
        if (c == 'n' && p_ + 4 <= end_ && p_[1] == 'u' && p_[2] == 'l' && p_[3] == 'l') {
            p_ += 4;
            out = Value::Null();
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const char* start = p_;
            bool is_float = false;
            if (*p_ == '-') ++p_;
            while (p_ < end_ && *p_ >= '0' && *p_ <= '9') ++p_;
            if (p_ < end_ && *p_ == '.') {
                is_float = true;
                ++p_;
                while (p_ < end_ && *p_ >= '0' && *p_ <= '9') ++p_;
            }
            if (p_ < end_ && (*p_ == 'e' || *p_ == 'E')) {
                is_float = true;
                ++p_;
                if (p_ < end_ && (*p_ == '+' || *p_ == '-')) ++p_;
                while (p_ < end_ && *p_ >= '0' && *p_ <= '9') ++p_;
            }
            std::string num(start, p_);
            if (is_float) {
                out = Value::Double(std::strtod(num.c_str(), nullptr));
            } else {
                out = Value::Int(std::strtoll(num.c_str(), nullptr, 10));
            }
            return true;
        }
        return false;
    }

public:
    Parser(const char* data, size_t len) : p_(data), end_(data + len) {}
    bool parse(Value& out) { return parse_value(out, 0); }
};

inline bool Parse(const std::string& text, Value& out) {
    Parser p(text.data(), text.size());
    return p.parse(out);
}

inline void EscapeString(const std::string& in, std::string& out) {
    out.push_back('"');
    for (unsigned char c : in) {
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
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back((char)c);
                }
                break;
        }
    }
    out.push_back('"');
}

inline void DumpRec(const Value& v, std::string& out, int indent, int level) {
    auto nl = [&]() {
        if (indent > 0) {
            out.push_back('\n');
            out.append((size_t)(indent * level), ' ');
        }
    };
    switch (v.type) {
        case Value::Type::Null: out += "null"; break;
        case Value::Type::Bool: out += (v.b ? "true" : "false"); break;
        case Value::Type::Int: out += std::to_string(v.i); break;
        case Value::Type::Double: {
            char buf[64];
            if (std::isnan(v.d) || std::isinf(v.d)) out += "0";
            else {
                std::snprintf(buf, sizeof(buf), "%.6g", v.d);
                out += buf;
            }
            break;
        }
        case Value::Type::String: EscapeString(v.s, out); break;
        case Value::Type::Array: {
            out.push_back('[');
            for (size_t i = 0; i < v.arr.size(); ++i) {
                if (i) out.push_back(',');
                if (indent > 0) {
                    out.push_back('\n');
                    out.append((size_t)(indent * (level + 1)), ' ');
                }
                DumpRec(v.arr[i], out, indent, level + 1);
            }
            if (!v.arr.empty()) nl();
            out.push_back(']');
            break;
        }
        case Value::Type::Object: {
            out.push_back('{');
            bool first = true;
            for (const auto& kv : v.obj) {
                if (!first) out.push_back(',');
                first = false;
                if (indent > 0) {
                    out.push_back('\n');
                    out.append((size_t)(indent * (level + 1)), ' ');
                }
                EscapeString(kv.first, out);
                out += (indent > 0 ? ": " : ":");
                DumpRec(kv.second, out, indent, level + 1);
            }
            if (!v.obj.empty()) nl();
            out.push_back('}');
            break;
        }
    }
}

inline std::string Dump(const Value& v, int indent = 2) {
    std::string out;
    out.reserve(1024);
    DumpRec(v, out, indent, 0);
    return out;
}

}  // namespace json_mini
