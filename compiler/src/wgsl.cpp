#include "wgsl.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <string_view>
#include <vector>

namespace caliper {
namespace {

// WGSL has no literal for infinity and rejects constants outside the f32 range, so
// very large values (such as the distance to an empty shape) are clamped to this.
constexpr double kLargest = 1e30;

std::string literal(double value) {
  if (std::isnan(value) || value > kLargest) value = kLargest;
  if (value < -kLargest) value = -kLargest;

  std::array<char, 32> buffer;
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                    std::chars_format::general, 9);
  std::string text{buffer.data(), result.ptr};
  // A literal without a '.' or exponent would be an integer.
  if (text.find_first_of(".e") == std::string::npos) text += ".0";
  return text;
}

bool is_leaf(Op op) {
  return op == Op::Constant || op == Op::Parameter || op == Op::X || op == Op::Y || op == Op::Z;
}

// How a node is referred to by the statements that use it.
std::string reference(const Graph& graph, NodeId id) {
  const Node& node = graph[id];
  switch (node.op) {
    case Op::Constant:
      return literal(node.value);
    case Op::Parameter:
      return "caliper_param(" + std::to_string(node.parameter) + "u)";
    case Op::X:
      return "p.x";
    case Op::Y:
      return "p.y";
    case Op::Z:
      return "p.z";
    default:
      return "v" + std::to_string(id);
  }
}

std::string call(std::string_view function, const std::string& a) {
  return std::string{function} + "(" + a + ")";
}

std::string call(std::string_view function, const std::string& a, const std::string& b) {
  return std::string{function} + "(" + a + ", " + b + ")";
}

std::string expression(const Graph& graph, const Node& node) {
  const std::string a = reference(graph, node.a);
  const std::string b = reference(graph, node.b);
  switch (node.op) {
    case Op::Negate:
      return "-" + a;
    case Op::Abs:
      return call("abs", a);
    case Op::Sqrt:
      return call("sqrt", a);
    case Op::Sin:
      return call("sin", a);
    case Op::Cos:
      return call("cos", a);
    case Op::Add:
      return a + " + " + b;
    case Op::Subtract:
      return a + " - " + b;
    case Op::Multiply:
      return a + " * " + b;
    case Op::Divide:
      return a + " / " + b;
    case Op::Min:
      return call("min", a, b);
    case Op::Max:
      return call("max", a, b);
    default:
      return a;  // leaves are never emitted as statements
  }
}

// Marks the nodes `root` depends on. Operands have smaller ids than their users, so
// one pass from the root downwards reaches everything.
std::vector<bool> reachable_from(const Graph& graph, NodeId root) {
  std::vector<bool> reachable(root + 1, false);
  reachable[root] = true;
  for (NodeId id = root + 1; id-- > 0;) {
    if (!reachable[id]) continue;
    const Node& node = graph[id];
    if (is_leaf(node.op)) continue;
    reachable[node.a] = true;
    reachable[node.b] = true;  // unary nodes leave b at 0, which is harmless to mark
  }
  return reachable;
}

}  // namespace

std::string emit_wgsl(const Graph& graph, NodeId root) {
  const std::vector<bool> reachable = reachable_from(graph, root);

  std::string out = "fn caliper_sdf(p: vec3f) -> f32 {\n";
  for (NodeId id = 0; id <= root; ++id) {
    const Node& node = graph[id];
    if (!reachable[id] || is_leaf(node.op)) continue;
    out += "  let v" + std::to_string(id) + " = " + expression(graph, node) + ";\n";
  }
  out += "  return " + reference(graph, root) + ";\n}\n";
  return out;
}

}  // namespace caliper
