// OBSIDIAN - JSON value library implementation.
#include "ui/json/json_value.h"

#include <cmath>
#include <cstdio>
#include <sstream>
#include <stdexcept>

namespace obsidian::ui::json {

bool Value::as_bool(bool def) const {
    if (is_bool()) return bool_;
    return def;
}
double Value::as_number(double def) const {
    if (is_number()) return number_;
    return def;
}
const std::string& Value::as_string() const {
    static const std::string kEmpty;
    if (is_string()) return string_;
    return kEmpty;
}
const Array& Value::as_array() const {
    static const Array kEmpty;
    if (is_array()) return array_;
    return kEmpty;
}
const Object& Value::as_object() const {
    static const Object kEmpty;
    if (is_object()) return object_;
    return kEmpty;
}

const Value* Value::find(const std::string& key) const {
    if (!is_object()) return nullptr;
    auto it = object_.find(key);
    return it == object_.end() ? nullptr : &it->second;
}
bool Value::has(const std::string& key) const { return find(key) != nullptr; }

const Value& Value::at(const std::string& key) const {
    const Value* v = find(key);
    if (!v) throw std::out_of_range("JSON value: missing key '" + key + "'");
    return *v;
}
Value& Value::at(const std::string& key) {
    if (type_ != Type::Object) type_ = Type::Object;
    return object_[key];
}

std::string Value::get_string(const std::string& key, const std::string& def) const {
    const Value* v = find(key);
    return v && v->is_string() ? v->string_ : def;
}
double Value::get_number(const std::string& key, double def) const {
    const Value* v = find(key);
    return v && v->is_number() ? v->number_ : def;
}
bool Value::get_bool(const std::string& key, bool def) const {
    const Value* v = find(key);
    return v && v->is_bool() ? v->bool_ : def;
}
const Value* Value::get(const std::string& key) const { return find(key); }

std::string Value::dump(bool pretty) const {
    std::ostringstream os;
    if (pretty) dump_pretty(os, 0);
    else dump_compact(os);
    return os.str();
}

void Value::dump_compact(std::ostream& os) const {
    switch (type_) {
        case Type::Null: os << "null"; break;
        case Type::Bool: os << (bool_ ? "true" : "false"); break;
        case Type::Number: {
            if (std::isnan(number_)) os << "null";
            else if (std::floor(number_) == number_ && std::abs(number_) < 1e15)
                os << (long long)number_;
            else os << number_;
            break;
        }
        case Type::String: dump_string(os, string_); break;
        case Type::Array: {
            os << '[';
            for (size_t i = 0; i < array_.size(); ++i) {
                if (i) os << ',';
                array_[i].dump_compact(os);
            }
            os << ']';
            break;
        }
        case Type::Object: {
            os << '{';
            bool first = true;
            for (const auto& [k, v] : object_) {
                if (!first) os << ',';
                first = false;
                dump_string(os, k);
                os << ':';
                v.dump_compact(os);
            }
            os << '}';
            break;
        }
    }
}

void Value::dump_pretty(std::ostream& os, int depth) const {
    const char* pad = "  ";
    switch (type_) {
        case Type::Null: os << "null"; break;
        case Type::Bool: os << (bool_ ? "true" : "false"); break;
        case Type::Number: {
            if (std::floor(number_) == number_ && std::abs(number_) < 1e15)
                os << (long long)number_;
            else os << number_;
            break;
        }
        case Type::String: dump_string(os, string_); break;
        case Type::Array: {
            if (array_.empty()) { os << "[]"; break; }
            os << "[\n";
            for (size_t i = 0; i < array_.size(); ++i) {
                os << std::string((depth + 1) * 2, ' ');
                array_[i].dump_pretty(os, depth + 1);
                if (i + 1 < array_.size()) os << ',';
                os << '\n';
            }
            os << std::string(depth * 2, ' ') << ']';
            break;
        }
        case Type::Object: {
            if (object_.empty()) { os << "{}"; break; }
            os << "{\n";
            bool first = true;
            for (const auto& [k, v] : object_) {
                if (!first) os << ",\n";
                first = false;
                os << std::string((depth + 1) * 2, ' ');
                dump_string(os, k);
                os << ": ";
                v.dump_pretty(os, depth + 1);
            }
            os << '\n' << std::string(depth * 2, ' ') << '}';
            break;
        }
    }
}

void Value::dump_string(std::ostream& os, const std::string& s) const {
    os << '"';
    for (char c : s) {
        switch (c) {
            case '"': os << "\\\""; break;
            case '\\': os << "\\\\"; break;
            case '\b': os << "\\b"; break;
            case '\f': os << "\\f"; break;
            case '\n': os << "\\n"; break;
            case '\r': os << "\\r"; break;
            case '\t': os << "\\t"; break;
            default:
                if ((unsigned char)c < 0x20) {
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", (unsigned char)c);
                    os << buf;
                } else os << c;
        }
    }
    os << '"';
}

Value Value::parse(const std::string& text) {
    Value v;
    parse(text, v);
    return v;
}

bool Value::parse(const std::string& text, Value& out) {
    Parser p(text);
    return p.parse(out);
}

// ---------------------------------------------------------------------------
// Parser
// ---------------------------------------------------------------------------

bool Parser::parse(Value& out) {
    skip_ws();
    if (!parse_value(out)) return false;
    skip_ws();
    if (pos_ != s_.size()) {
        fail(pos_); // trailing garbage
        return false;
    }
    return true;
}

bool Parser::skip_ws() {
    while (pos_ < s_.size()) {
        char c = s_[pos_];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++pos_;
        else break;
    }
    return true;
}

bool Parser::expect(char c) {
    if (pos_ >= s_.size() || s_[pos_] != c) {
        fail(pos_);
        return false;
    }
    ++pos_;
    return true;
}

bool Parser::parse_value(Value& out) {
    skip_ws();
    if (pos_ >= s_.size()) { fail(pos_); return false; }
    char c = s_[pos_];
    switch (c) {
        case '{': {
            Object o;
            if (!parse_object(o)) return false;
            out = std::move(o);
            return true;
        }
        case '[': {
            Array a;
            if (!parse_array(a)) return false;
            out = std::move(a);
            return true;
        }
        case '"': {
            std::string str;
            if (!parse_string(str)) return false;
            out = std::move(str);
            return true;
        }
        case 't':
            if (s_.compare(pos_, 4, "true") == 0) { out = true; pos_ += 4; return true; }
            fail(pos_); return false;
        case 'f':
            if (s_.compare(pos_, 5, "false") == 0) { out = false; pos_ += 5; return true; }
            fail(pos_); return false;
        case 'n':
            if (s_.compare(pos_, 4, "null") == 0) { out = Value(); pos_ += 4; return true; }
            fail(pos_); return false;
        default:
            if (c == '-' || (c >= '0' && c <= '9')) {
                double n;
                if (!parse_number(n)) return false;
                out = n;
                return true;
            }
            fail(pos_);
            return false;
    }
}

bool Parser::parse_object(Object& out) {
    if (!expect('{')) return false;
    skip_ws();
    if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
    while (true) {
        skip_ws();
        std::string key;
        if (!parse_string(key)) return false;
        skip_ws();
        if (!expect(':')) return false;
        Value v;
        if (!parse_value(v)) return false;
        out[key] = std::move(v);
        skip_ws();
        if (pos_ >= s_.size()) { fail(pos_); return false; }
        char c = s_[pos_];
        if (c == ',') { ++pos_; continue; }
        if (c == '}') { ++pos_; return true; }
        fail(pos_);
        return false;
    }
}

bool Parser::parse_array(Array& out) {
    if (!expect('[')) return false;
    skip_ws();
    if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
    while (true) {
        Value v;
        if (!parse_value(v)) return false;
        out.push_back(std::move(v));
        skip_ws();
        if (pos_ >= s_.size()) { fail(pos_); return false; }
        char c = s_[pos_];
        if (c == ',') { ++pos_; continue; }
        if (c == ']') { ++pos_; return true; }
        fail(pos_);
        return false;
    }
}

bool Parser::parse_string(std::string& out) {
    if (!expect('"')) return false;
    out.clear();
    while (pos_ < s_.size()) {
        char c = s_[pos_++];
        if (c == '"') return true;
        if (c != '\\') { out += c; continue; }
        if (pos_ >= s_.size()) { fail(pos_ - 1); return false; }
        char esc = s_[pos_++];
        switch (esc) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                if (pos_ + 4 > s_.size()) { fail(pos_); return false; }
                unsigned cp = 0;
                for (int i = 0; i < 4; ++i) {
                    char h = s_[pos_++];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                    else { fail(pos_ - 1); return false; }
                }
                // Encode codepoint as UTF-8.
                if (cp < 0x80) out += (char)cp;
                else if (cp < 0x800) {
                    out += (char)(0xC0 | (cp >> 6));
                    out += (char)(0x80 | (cp & 0x3F));
                } else {
                    out += (char)(0xE0 | (cp >> 12));
                    out += (char)(0x80 | ((cp >> 6) & 0x3F));
                    out += (char)(0x80 | (cp & 0x3F));
                }
                break;
            }
            default: fail(pos_ - 1); return false;
        }
    }
    fail(pos_); // unterminated string
    return false;
}

bool Parser::parse_number(double& out) {
    size_t start = pos_;
    if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
    if (pos_ >= s_.size()) { fail(start); return false; }
    if (s_[pos_] == '0') {
        ++pos_;
    } else if (s_[pos_] >= '1' && s_[pos_] <= '9') {
        while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
    } else {
        fail(start);
        return false;
    }
    if (pos_ < s_.size() && s_[pos_] == '.') {
        ++pos_;
        size_t digits = 0;
        while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') { ++pos_; ++digits; }
        if (!digits) { fail(start); return false; }
    }
    if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
        ++pos_;
        if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
        size_t digits = 0;
        while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') { ++pos_; ++digits; }
        if (!digits) { fail(start); return false; }
    }
    out = std::stod(s_.substr(start, pos_ - start));
    return true;
}

} // namespace obsidian::ui::json
