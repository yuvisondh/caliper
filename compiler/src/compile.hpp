#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "diagnostic.hpp"
#include "ir.hpp"
#include "types.hpp"

namespace caliper {

// A `param` declaration. Values are in millimetres or radians.
struct Parameter {
  std::string name;
  double default_value = 0.0;
  double low = 0.0;
  double high = 0.0;
  Dimension dimension;

  // True if the program's structure depends on this value (a loop count or an `if`
  // condition). Changing a structural parameter requires compiling again; changing
  // any other parameter only requires evaluating the graph with a new value.
  bool structural = false;
};

struct Program {
  Graph graph;
  std::optional<NodeId> root;  // distance to the exported shape; absent if there are errors
  std::vector<Parameter> parameters;
  std::vector<Diagnostic> diagnostics;
};

// Compiles source text to a distance expression.
//
// `parameter_values` overrides parameter defaults, in declaration order. It only
// affects the result for structural parameters; the rest stay symbolic in the graph.
Program compile(std::string_view source, std::span<const double> parameter_values = {});

}  // namespace caliper
