#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace obsidian::resources {

struct JsonValue {
    enum class Type { Null, Boolean, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string text;
    std::vector<JsonValue> array;
    std::map<std::string, JsonValue> object;
    const JsonValue* get(const std::string& key) const;
};

class JsonParser {
public:
    JsonParser(const std::uint8_t* bytes, std::size_t size) : bytes_(bytes), size_(size) {}
    bool parse(JsonValue& value, std::string* error = nullptr);
private:
    bool value(JsonValue& output, int depth, std::string& error);
    bool string(std::string& output, std::string& error);
    void whitespace();
    const std::uint8_t* bytes_ = nullptr;
    std::size_t size_ = 0;
    std::size_t position_ = 0;
};

} // namespace obsidian::resources
