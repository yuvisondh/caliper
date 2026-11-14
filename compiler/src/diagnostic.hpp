#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "source.hpp"

namespace caliper {

// One problem found in a program. Every stage of the compiler reports errors as
// diagnostics rather than throwing, so all consumers see the same data.
struct Diagnostic {
  std::string code;     // stable identifier, e.g. "E0001"
  std::string message;  // what is wrong
  Span span;            // where it is
  std::string help;     // how to fix it; may be empty
};

// Serialises diagnostics to the JSON format shared by the CLI, the editor and tests.
std::string to_json(const std::vector<Diagnostic>& diagnostics, std::string_view source);

}  // namespace caliper
