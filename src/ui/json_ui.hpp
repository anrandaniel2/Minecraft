#pragma once
// Bedrock JSON-UI loader (subset, honest scope):
//   * top-level object mapping control names to definitions
//   * "type" selects the widget; unknown types become panels that keep
//     their original type name (layout still applies)
//   * "controls" arrays nest children (also "children" tolerated)
//   * "main@namespace" style names register an inheritable definition;
//     a control referencing "name@namespace" inherits unexplained fields
//     from that definition within the same file
//   * "$variable" string values substitute from the provided variables
//   * size/offset arrays, anchors, layer, visible, alpha are honoured
// Unsupported (documented gaps): bindings/expressions, data bindings to
// game state, animations, and cross-file inheritance.
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

#include "../engine/core/json.hpp"
#include "ui.hpp"

namespace obsidian {

struct JsonUiOptions {
    std::unordered_map<std::string, std::string> variables;
    std::string root_control; // empty = first panel-like control, else named
};

class JsonUiLoader {
public:
    // Builds a screen root from a JSON-UI document. Returns nullopt on
    // malformed JSON (error describes the byte offset).
    static std::optional<std::unique_ptr<Widget>> load(const std::string& text,
                                                       const JsonUiOptions& options = {},
                                                       std::string* error = nullptr);
};

} // namespace obsidian
