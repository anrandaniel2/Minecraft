#pragma once
// Minimal dependency-free JSON value, parser and serializer used for pack
// manifests, Bedrock block definitions, JSON-UI sources and the local
// networking bridge. Integers that fit become exact accessors via as_int().
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace obsidian {

class JsonValue {
public:
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<JsonValue>;
    using Object = std::vector<std::pair<std::string, JsonValue>>;

    JsonValue() = default;
    JsonValue(bool v) : type_(Type::Bool), bool_(v) {}
    JsonValue(double v) : type_(Type::Number), number_(v) {}
    JsonValue(int64_t v) : type_(Type::Number), number_(static_cast<double>(v)) {}
    JsonValue(std::string v) : type_(Type::String), string_(std::move(v)) {}
    JsonValue(const char* v) : type_(Type::String), string_(v) {}
    JsonValue(Array v) : type_(Type::Array), array_(std::move(v)) {}
    JsonValue(Object v) : type_(Type::Object), object_(std::move(v)) {}

    static JsonValue null() { return {}; }
    static JsonValue object() { return JsonValue(Object{}); }
    static JsonValue array() { return JsonValue(Array{}); }

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_bool() const { return type_ == Type::Bool; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_string() const { return type_ == Type::String; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    bool as_bool(bool fallback = false) const { return type_ == Type::Bool ? bool_ : fallback; }
    double as_number(double fallback = 0.0) const {
        return type_ == Type::Number ? number_ : fallback;
    }
    int64_t as_int(int64_t fallback = 0) const {
        return type_ == Type::Number ? static_cast<int64_t>(number_) : fallback;
    }
    const std::string& as_string() const {
        static const std::string empty;
        return type_ == Type::String ? string_ : empty;
    }
    const Array& as_array() const {
        static const Array empty;
        return type_ == Type::Array ? array_ : empty;
    }
    const Object& as_object() const {
        static const Object empty;
        return type_ == Type::Object ? object_ : empty;
    }
    const JsonValue* find(std::string_view key) const {
        if (type_ != Type::Object) return nullptr;
        for (const auto& [k, v] : object_)
            if (k == key) return &v;
        return nullptr;
    }
    JsonValue* find(std::string_view key) {
        if (type_ != Type::Object) return nullptr;
        for (auto& [k, v] : object_)
            if (k == key) return &v;
        return nullptr;
    }
    void set(std::string key, JsonValue value) {
        if (type_ != Type::Object) {
            type_ = Type::Object;
            object_.clear();
        }
        if (auto* existing = find(key)) {
            *existing = std::move(value);
            return;
        }
        object_.emplace_back(std::move(key), std::move(value));
    }
    void push(JsonValue value) {
        if (type_ != Type::Array) {
            type_ = Type::Array;
            array_.clear();
        }
        array_.push_back(std::move(value));
    }
    std::string dump(int indent = -1) const;

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    Array array_;
    Object object_;
};

// Parses one complete JSON document. Returns nullopt on malformed input and
// sets `error` (when given) to a human-readable reason with byte offset.
std::optional<JsonValue> parse_json(std::string_view text, std::string* error = nullptr);

} // namespace obsidian
