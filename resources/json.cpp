#include "resources/json.h"

#include <cmath>
#include <cstdlib>

namespace obsidian::resources {

const JsonValue* JsonValue::get(const std::string& key) const {
    if (type != Type::Object) return nullptr;
    const auto it = object.find(key);
    return it == object.end() ? nullptr : &it->second;
}

void JsonParser::whitespace() {
    while (position_ < size_ && (bytes_[position_] == ' ' || bytes_[position_] == '\n' ||
           bytes_[position_] == '\r' || bytes_[position_] == '\t')) ++position_;
}

bool JsonParser::string(std::string& output, std::string& error) {
    if (position_ >= size_ || bytes_[position_] != '"') { error = "expected string"; return false; }
    ++position_;
    output.clear();
    while (position_ < size_) {
        const auto c = bytes_[position_++];
        if (c == '"') return true;
        if (c < 0x20) { error = "control character in string"; return false; }
        if (c != '\\') { output.push_back(static_cast<char>(c)); continue; }
        if (position_ >= size_) { error = "truncated escape"; return false; }
        const auto escaped = bytes_[position_++];
        switch (escaped) {
        case '"': output.push_back('"'); break;
        case '\\': output.push_back('\\'); break;
        case '/': output.push_back('/'); break;
        case 'b': output.push_back('\b'); break;
        case 'f': output.push_back('\f'); break;
        case 'n': output.push_back('\n'); break;
        case 'r': output.push_back('\r'); break;
        case 't': output.push_back('\t'); break;
        case 'u': {
            if (size_ - position_ < 4) { error = "truncated unicode escape"; return false; }
            std::uint32_t code = 0;
            for (int i = 0; i < 4; ++i) {
                const char h = static_cast<char>(bytes_[position_++]);
                code <<= 4;
                if (h >= '0' && h <= '9') code += h - '0';
                else if (h >= 'a' && h <= 'f') code += h - 'a' + 10;
                else if (h >= 'A' && h <= 'F') code += h - 'A' + 10;
                else { error = "invalid unicode escape"; return false; }
            }
            if (code <= 0x7f) output.push_back(static_cast<char>(code));
            else if (code <= 0x7ff) {
                output.push_back(static_cast<char>(0xc0 | (code >> 6)));
                output.push_back(static_cast<char>(0x80 | (code & 0x3f)));
            } else {
                output.push_back(static_cast<char>(0xe0 | (code >> 12)));
                output.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
                output.push_back(static_cast<char>(0x80 | (code & 0x3f)));
            }
            break;
        }
        default: error = "invalid escape"; return false;
        }
    }
    error = "unterminated string";
    return false;
}

bool JsonParser::value(JsonValue& output, int depth, std::string& error) {
    if (depth > 128) { error = "JSON nesting limit"; return false; }
    whitespace();
    if (position_ >= size_) { error = "expected JSON value"; return false; }
    const auto c = bytes_[position_];
    if (c == '"') {
        output.type = JsonValue::Type::String;
        return string(output.text, error);
    }
    if (c == '{') {
        ++position_;
        output.type = JsonValue::Type::Object;
        whitespace();
        if (position_ < size_ && bytes_[position_] == '}') { ++position_; return true; }
        for (;;) {
            whitespace();
            std::string key;
            if (!string(key, error)) return false;
            whitespace();
            if (position_ >= size_ || bytes_[position_++] != ':') { error = "expected colon"; return false; }
            JsonValue child;
            if (!value(child, depth + 1, error)) return false;
            output.object[std::move(key)] = std::move(child);
            whitespace();
            if (position_ >= size_) { error = "unterminated object"; return false; }
            const auto delimiter = bytes_[position_++];
            if (delimiter == '}') return true;
            if (delimiter != ',') { error = "expected object delimiter"; return false; }
        }
    }
    if (c == '[') {
        ++position_;
        output.type = JsonValue::Type::Array;
        whitespace();
        if (position_ < size_ && bytes_[position_] == ']') { ++position_; return true; }
        for (;;) {
            JsonValue child;
            if (!value(child, depth + 1, error)) return false;
            output.array.push_back(std::move(child));
            whitespace();
            if (position_ >= size_) { error = "unterminated array"; return false; }
            const auto delimiter = bytes_[position_++];
            if (delimiter == ']') return true;
            if (delimiter != ',') { error = "expected array delimiter"; return false; }
        }
    }
    if (c == 't' && size_ - position_ >= 4 && std::string(reinterpret_cast<const char*>(bytes_ + position_), 4) == "true") {
        position_ += 4; output.type = JsonValue::Type::Boolean; output.boolean = true; return true;
    }
    if (c == 'f' && size_ - position_ >= 5 && std::string(reinterpret_cast<const char*>(bytes_ + position_), 5) == "false") {
        position_ += 5; output.type = JsonValue::Type::Boolean; output.boolean = false; return true;
    }
    if (c == 'n' && size_ - position_ >= 4 && std::string(reinterpret_cast<const char*>(bytes_ + position_), 4) == "null") {
        position_ += 4; output.type = JsonValue::Type::Null; return true;
    }
    const auto start = position_;
    if (bytes_[position_] == '-') ++position_;
    while (position_ < size_ && ((bytes_[position_] >= '0' && bytes_[position_] <= '9') ||
           bytes_[position_] == '.' || bytes_[position_] == 'e' || bytes_[position_] == 'E' ||
           bytes_[position_] == '+' || bytes_[position_] == '-')) ++position_;
    if (start == position_) { error = "invalid JSON value"; return false; }
    const std::string number(reinterpret_cast<const char*>(bytes_ + start), position_ - start);
    char* end = nullptr;
    output.number = std::strtod(number.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(output.number)) { error = "invalid number"; return false; }
    output.type = JsonValue::Type::Number;
    return true;
}

bool JsonParser::parse(JsonValue& output, std::string* error) {
    std::string local_error;
    if (!value(output, 0, local_error)) {
        if (error) *error = local_error;
        return false;
    }
    whitespace();
    if (position_ != size_) {
        if (error) *error = "trailing JSON data";
        return false;
    }
    return true;
}

} // namespace obsidian::resources
