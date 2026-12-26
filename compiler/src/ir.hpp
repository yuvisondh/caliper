#pragma once

#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace caliper {

// A shape is compiled to one arithmetic expression: its signed distance at a point
// (x, y, z). Negative is inside, positive is outside. The Graph stores that expression.

using NodeId = std::uint32_t;

enum class Op : std::uint8_t {
  // Leaves
  Constant,
  Parameter,  // a `param` value, supplied when the graph is evaluated
  X,
  Y,
  Z,

  // One operand
  Negate,
  Abs,
  Sqrt,
  Sin,
  Cos,

  // Two operands
  Add,
  Subtract,
  Multiply,
  Divide,
  Min,
  Max,
};

// The result of an operation on plain numbers. One-operand operations ignore `b`.
double apply(Op op, double a, double b = 0.0);

struct Node {
  Op op;
  NodeId a = 0;                 // first operand
  NodeId b = 0;                 // second operand
  double value = 0.0;           // Constant only
  std::uint32_t parameter = 0;  // Parameter only
};

// An expression graph in which every distinct subexpression is stored exactly once.
//
// Nodes are appended in dependency order: a node's operands always have smaller ids.
// The node list can therefore be executed front to back as a straight-line program,
// which is what the interpreter and the shader generator both do.
class Graph {
 public:
  NodeId constant(double value);
  NodeId parameter(std::uint32_t index);
  NodeId x() { return intern(Node{Op::X}); }
  NodeId y() { return intern(Node{Op::Y}); }
  NodeId z() { return intern(Node{Op::Z}); }

  // Operations on constants are computed immediately rather than stored, and
  // operations that cannot change a value (such as adding zero) return it unchanged.
  NodeId unary(Op op, NodeId a);
  NodeId binary(Op op, NodeId a, NodeId b);

  const Node& operator[](NodeId id) const { return nodes_[id]; }
  std::size_t size() const { return nodes_.size(); }

 private:
  struct NodeHash {
    std::size_t operator()(const Node& node) const;
  };
  struct NodeEqual {
    bool operator()(const Node& lhs, const Node& rhs) const;
  };

  NodeId intern(const Node& node);

  std::vector<Node> nodes_;
  std::unordered_map<Node, NodeId, NodeHash, NodeEqual> ids_;
};

struct Point {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
};

// The reference interpreter: computes the value of `root` at `point`. It is slow and
// simple on purpose, because the other backends are tested against it.
double evaluate(const Graph& graph, NodeId root, Point point,
                std::span<const double> parameters = {});

}  // namespace caliper
