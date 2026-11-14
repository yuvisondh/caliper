#pragma once

#include <string>

#include "ir.hpp"

namespace caliper {

// Generates a WGSL function computing the graph's value at a point:
//
//   fn caliper_sdf(p: vec3f) -> f32 { ... }
//
// The shader that includes it must define `fn caliper_param(index: u32) -> f32`,
// which supplies the current value of each `param`.
//
// Each node becomes one `let` statement. Browsers limit how deeply expressions may
// nest, and a flat sequence of statements has no nesting however large the shape is.
std::string emit_wgsl(const Graph& graph, NodeId root);

}  // namespace caliper
