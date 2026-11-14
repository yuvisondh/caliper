#include "ir.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>
#include <utility>

namespace caliper {
namespace {

double apply_unary(Op op, double a) {
  switch (op) {
    case Op::Negate:
      return -a;
    case Op::Abs:
      return std::abs(a);
    case Op::Sqrt:
      return std::sqrt(a);
    case Op::Sin:
      return std::sin(a);
    case Op::Cos:
      return std::cos(a);
    default:
      return 0.0;
  }
}

double apply_binary(Op op, double a, double b) {
  switch (op) {
    case Op::Add:
      return a + b;
    case Op::Subtract:
      return a - b;
    case Op::Multiply:
      return a * b;
    case Op::Divide:
      return a / b;
    case Op::Min:
      return std::min(a, b);
    case Op::Max:
      return std::max(a, b);
    default:
      return 0.0;
  }
}

bool is_commutative(Op op) {
  return op == Op::Add || op == Op::Multiply || op == Op::Min || op == Op::Max;
}

void combine(std::size_t& seed, std::uint64_t value) {
  seed ^= std::hash<std::uint64_t>{}(value) + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
}

}  // namespace

std::size_t Graph::NodeHash::operator()(const Node& node) const {
  std::size_t seed = static_cast<std::size_t>(node.op);
  combine(seed, node.a);
  combine(seed, node.b);
  combine(seed, std::bit_cast<std::uint64_t>(node.value));
  combine(seed, node.parameter);
  return seed;
}

// Constants compare by bit pattern so that NaN equals itself and the table stays sound.
bool Graph::NodeEqual::operator()(const Node& lhs, const Node& rhs) const {
  return lhs.op == rhs.op && lhs.a == rhs.a && lhs.b == rhs.b &&
         std::bit_cast<std::uint64_t>(lhs.value) == std::bit_cast<std::uint64_t>(rhs.value) &&
         lhs.parameter == rhs.parameter;
}

NodeId Graph::intern(const Node& node) {
  const auto [entry, inserted] = ids_.try_emplace(node, static_cast<NodeId>(nodes_.size()));
  if (inserted) nodes_.push_back(node);
  return entry->second;
}

NodeId Graph::constant(double value) {
  Node node{Op::Constant};
  node.value = value;
  return intern(node);
}

NodeId Graph::parameter(std::uint32_t index) {
  Node node{Op::Parameter};
  node.parameter = index;
  return intern(node);
}

NodeId Graph::unary(Op op, NodeId a) {
  if (nodes_[a].op == Op::Constant) return constant(apply_unary(op, nodes_[a].value));
  return intern(Node{op, a});
}

NodeId Graph::binary(Op op, NodeId a, NodeId b) {
  if (nodes_[a].op == Op::Constant && nodes_[b].op == Op::Constant) {
    return constant(apply_binary(op, nodes_[a].value, nodes_[b].value));
  }
  // Drop operations that cannot change the value: x + 0, x - 0, x * 1 and x / 1.
  const auto is_constant = [this](NodeId id, double value) {
    return nodes_[id].op == Op::Constant && nodes_[id].value == value;
  };
  switch (op) {
    case Op::Add:
      if (is_constant(a, 0.0)) return b;
      if (is_constant(b, 0.0)) return a;
      break;
    case Op::Subtract:
      if (is_constant(b, 0.0)) return a;
      break;
    case Op::Multiply:
      if (is_constant(a, 1.0)) return b;
      if (is_constant(b, 1.0)) return a;
      break;
    case Op::Divide:
      if (is_constant(b, 1.0)) return a;
      break;
    default:
      break;
  }

  // Order the operands of commutative operations so `a + b` and `b + a` are one node.
  if (is_commutative(op) && a > b) std::swap(a, b);
  return intern(Node{op, a, b});
}

double evaluate(const Graph& graph, NodeId root, Point point,
                std::span<const double> parameters) {
  std::vector<double> values(root + 1);
  for (NodeId id = 0; id <= root; ++id) {
    const Node& node = graph[id];
    switch (node.op) {
      case Op::Constant:
        values[id] = node.value;
        break;
      case Op::Parameter:
        values[id] = parameters[node.parameter];
        break;
      case Op::X:
        values[id] = point.x;
        break;
      case Op::Y:
        values[id] = point.y;
        break;
      case Op::Z:
        values[id] = point.z;
        break;
      case Op::Negate:
      case Op::Abs:
      case Op::Sqrt:
      case Op::Sin:
      case Op::Cos:
        values[id] = apply_unary(node.op, values[node.a]);
        break;
      case Op::Add:
      case Op::Subtract:
      case Op::Multiply:
      case Op::Divide:
      case Op::Min:
      case Op::Max:
        values[id] = apply_binary(node.op, values[node.a], values[node.b]);
        break;
    }
  }
  return values[root];
}

}  // namespace caliper
