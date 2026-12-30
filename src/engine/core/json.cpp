#include "json.hpp"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>

namespace obsidian {
namespace {

void append_escaped(std::string& out, const std::string& s) {
    out.push_back('"');
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(c);
                }
        }
    }
    out.push_back('"');
}

void dump_into(std::string& out, const JsonValue& v, int indent, int depth) {
    auto pad = [&](int d) { if (indent >= 0) out.append(static_cast<size_t>(d * indent), ' '); };
    switch (v.type()) {
        case JsonValue::Type::Null: out += "null"; break;
        case JsonValue::Type::Bool: out += v.as_bool() ? "true" : "false"; break;
        case JsonValue::Type::Number: {
            double d = v.as_number();
            if (d == std::trunc(d) && std::abs(d) < 9.0e15) {
                out += std::to_string(static_cast<int64_t>(d));
            } else {
                char buf[40];
                std::snprintf(buf, sizeof(buf), "%.17g", d);
                out += buf;
            }
            break;
        }
        case JsonValue::Type::String: append_escaped(out, v.as_string()); break;
        case JsonValue::Type::Array: {
            out.push_back('[');
            bool first = true;
            for (const auto& e : v.as_array()) {
                if (!first) out.push_back(',');
                first = false;
                if (indent >= 0) { out.push_back('\n'); pad(depth + 1); }
                dump_into(out, e, indent, depth + 1);
            }
            if (indent >= 0 && !v.as_array().empty()) { out.push_back('\n'); pad(depth); }
            out.push_back(']');
            break;
        }
        case JsonValue::Type::Object: {
            out.push_back('{');
            bool first = true;
            for (const auto& [k, val] : v.as_object()) {
                if (!first) out.push_back(',');
                first = false;
                if (indent >= 0) { out.push_back('\n'); pad(depth + 1); }
                append_escaped(out, k);
                out += indent >= 0 ? ": " : ":";
                dump_into(out, val, indent, depth + 1);
            }
            if (indent >= 0 && !v.as_object().empty()) { out.push_back('\n'); pad(depth); }
            out.push_back('}');
            break;
        }
    }
}

class Parser {
public:
    Parser(std::string_view text, std::string& error) : text_(text), error_(error) {}
    std::optional<JsonValue> run() {
        auto v = parse_value(0);
        if (!v) return std::nullopt;
        skip_ws();
        if (pos_ != text_.size()) return fail<JsonValue>("trailing characters");
        return v;
    }

private:
    template <typename T>
    std::optional<T> fail(const char* msg) {
        error_ = std::string(msg) + " at byte " + std::to_string(pos_);
        return std::nullopt;
    }
    void skip_ws() {
        while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_])))
            ++pos_;
    }
    char peek() { return pos_ < text_.size() ? text_[pos_] : '\0'; }
    bool consume(char c) {
        skip_ws();
        if (peek() == c) { ++pos_; return true; }
        return false;
    }
    std::optional<JsonValue> parse_value(int depth) {
        if (depth > 128) return fail<JsonValue>("nesting too deep");
        skip_ws();
        char c = peek();
        if (c == '{') return parse_object(depth);
        if (c == '[') return parse_array(depth);
        if (c == '"') {
            auto s = parse_string();
            if (!s) return std::nullopt;
            return JsonValue(*s);
        }
        if (c == 't') return parse_literal("true", JsonValue(true));
        if (c == 'f') return parse_literal("false", JsonValue(false));
        if (c == 'n') return parse_literal("null", JsonValue());
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parse_number();
        return fail<JsonValue>("unexpected character");
    }
    std::optional<JsonValue> parse_literal(std::string_view lit, JsonValue value) {
        if (text_.substr(pos_, lit.size()) == lit) {
            pos_ += lit.size();
            return value;
        }
        return fail<JsonValue>("invalid literal");
    }
    std::optional<JsonValue> parse_object(int depth) {
        ++pos_; // {
        JsonValue::Object obj;
        skip_ws();
        if (consume('}')) return JsonValue(std::move(obj));
        while (true) {
            skip_ws();
            auto key = parse_string();
            if (!key) return std::nullopt;
            if (!consume(':')) return fail<JsonValue>("expected ':'");
            auto val = parse_value(depth + 1);
            if (!val) return std::nullopt;
            obj.emplace_back(std::move(*key), std::move(*val));
            if (consume(',')) continue;
            if (consume('}')) break;
            return fail<JsonValue>("expected ',' or '}'");
        }
        return JsonValue(std::move(obj));
    }
    std::optional<JsonValue> parse_array(int depth) {
        ++pos_; // [
        JsonValue::Array arr;
        skip_ws();
        if (consume(']')) return JsonValue(std::move(arr));
        while (true) {
            auto val = parse_value(depth + 1);
            if (!val) return std::nullopt;
            arr.push_back(std::move(*val));
            if (consume(',')) continue;
            if (consume(']')) break;
            return fail<JsonValue>("expected ',' or ']'");
        }
        return JsonValue(std::move(arr));
    }
    static void append_utf8(std::string& out, uint32_t cp) {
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
    std::optional<uint32_t> parse_hex4() {
        if (pos_ + 4 > text_.size()) return fail<uint32_t>("bad \\u escape");
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = text_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else return fail<uint32_t>("bad hex digit");
        }
        return v;
    }
    std::optional<std::string> parse_string() {
        skip_ws();
        if (peek() != '"') return fail<std::string>("expected string");
        ++pos_;
        std::string out;
        while (pos_ < text_.size()) {
            char c = text_[pos_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (pos_ >= text_.size()) break;
                char e = text_[pos_++];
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
                        auto cp = parse_hex4();
                        if (!cp) return std::nullopt;
                        uint32_t code = *cp;
                        if (code >= 0xD800 && code <= 0xDBFF && pos_ + 1 < text_.size() &&
                            text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            auto lo = parse_hex4();
                            if (!lo) return std::nullopt;
                            code = 0x10000 + ((code - 0xD800) << 10) + (*lo - 0xDC00);
                        }
                        append_utf8(out, code);
                        break;
                    }
                    default: return fail<std::string>("bad escape");
                }
            } else {
                out.push_back(c);
            }
        }
        return fail<std::string>("unterminated string");
    }
    std::optional<JsonValue> parse_number() {
        size_t start = pos_;
        if (peek() == '-') ++pos_;
        while (pos_ < text_.size() &&
               (std::isdigit(static_cast<unsigned char>(text_[pos_])) || text_[pos_] == '.' ||
                text_[pos_] == 'e' || text_[pos_] == 'E' || text_[pos_] == '+' ||
                text_[pos_] == '-'))
            ++pos_;
        std::string_view token = text_.substr(start, pos_ - start);
        double value = 0.0;
        auto res = std::from_chars(token.data(), token.data() + token.size(), value);
        if (res.ec != std::errc()) return fail<JsonValue>("invalid number");
        return JsonValue(value);
    }
    std::string_view text_;
    std::string& error_;
    size_t pos_ = 0;
};

} // namespace

std::string JsonValue::dump(int indent) const {
    std::string out;
    dump_into(out, *this, indent, 0);
    return out;
}

std::optional<JsonValue> parse_json(std::string_view text, std::string* error) {
    std::string local_error;
    Parser parser(text, local_error);
    auto result = parser.run();
    if (!result && error) *error = local_error;
    return result;
}

} // namespace obsidian
