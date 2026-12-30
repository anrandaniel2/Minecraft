// =============================================================================
// OBSIDIAN - Minimal JSON value library
// -----------------------------------------------------------------------------
// Self-contained JSON parser/encoder used by the JSON-UI system. Supports the
// full JSON grammar: objects, arrays, strings (with escapes), numbers,
// booleans, null. O(n) parse, no allocations beyond the value tree.
// =============================================================================
#pragma once

#include <iosfwd>
#include <string>
#include <vector>
#include <variant>
#include <map>

namespace obsidian::ui::json {

class Value;

using Object = std::map<std::string, Value>;
using Array = std::vector<Value>;

class Value {
public:
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };

    Value() : type_(Type::Null) {}
    Value(bool b) : type_(Type::Bool), bool_(b) {}
    Value(double n) : type_(Type::Number), number_(n) {}
    Value(const char* s) : type_(Type::String), string_(s) {}
    Value(std::string s) : type_(Type::String), string_(std::move(s)) {}
    Value(Array a) : type_(Type::Array), array_(std::move(a)) {}
    Value(Object o) : type_(Type::Object), object_(std::move(o)) {}

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_bool() const { return type_ == Type::Bool; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_string() const { return type_ == Type::String; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    bool as_bool(bool def = false) const;
    double as_number(double def = 0) const;
    const std::string& as_string() const;
    const Array& as_array() const;
    const Object& as_object() const;

    // Object helpers.
    const Value* find(const std::string& key) const;
    bool has(const std::string& key) const;
    const Value& at(const std::string& key) const; // throws on missing
    Value& at(const std::string& key);
    std::string get_string(const std::string& key, const std::string& def = "") const;
    double get_number(const std::string& key, double def = 0) const;
    bool get_bool(const std::string& key, bool def = false) const;
    const Value* get(const std::string& key) const;

    // Encode to text (stable, pretty-printed with 2-space indent when pretty).
    std::string dump(bool pretty = false) const;

    // Parse text into a Value. Returns false on syntax error.
    static bool parse(const std::string& text, Value& out);

    // Convenience parser.
    static Value parse(const std::string& text);

private:
    void dump_compact(std::ostream& os) const;
    void dump_pretty(std::ostream& os, int depth) const;
    void dump_string(std::ostream& os, const std::string& s) const;

    Type type_;
    bool bool_ = false;
    double number_ = 0;
    std::string string_;
    Array array_;
    Object object_;
};

// ---------------------------------------------------------------------------
// Parser internals (free functions, declared here for testability).
// ---------------------------------------------------------------------------
class Parser {
public:
    Parser(const std::string& text) : s_(text), pos_(0) {}
    bool parse(Value& out);
    // Position of the first syntax error (0 if none encountered so far).
    size_t error_pos() const { return errorPos_; }

private:
    bool skip_ws();
    bool parse_value(Value& out);
    bool parse_object(Object& out);
    bool parse_array(Array& out);
    bool parse_string(std::string& out);
    bool parse_number(double& out);
    bool expect(char c);

    const std::string& s_;
    size_t pos_ = 0;
    size_t errorPos_ = 0;
    void fail(size_t p) { if (!errorPos_) errorPos_ = p; }
};

} // namespace obsidian::ui::json
