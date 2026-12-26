#pragma once

#include <span>
#include <vector>

#include "ir.hpp"

namespace caliper {

// Every value a quantity can take, from `low` to `high`.
struct Interval {
  double low = 0.0;
  double high = 0.0;
};

// The result of an operation on every pair of values from two intervals. It may be
// wider than the true answer but never narrower.
Interval apply(Op op, Interval a, Interval b = {});

// One output of a graph, flattened for evaluating at many points.
//
// `evaluate` in ir.hpp allocates and walks the whole graph on every call. A tape keeps
// only the nodes its output needs, computes whatever does not depend on the point once,
// and reuses its storage, so meshing can afford millions of evaluations.
class Tape {
 public:
  Tape(const Graph& graph, NodeId root, std::span<const double> parameters);

  // The value at one point.
  double at(Point point);

  // Bounds on the value anywhere in the box between two opposite corners.
  Interval over(Point low, Point high);

  // A shorter tape with the same values inside the box last given to `over`. Where the
  // box is close to one part of a shape, the bounds prove the other parts can never be
  // the nearest, and everything that computes them is dropped.
  Tape simplified() const;

 private:
  Tape() = default;

  // Copies the steps that `result` depends on into this tape.
  void keep_used(const std::vector<Node>& steps, NodeId result);

  template <typename Value>
  Value run(std::vector<Value>& values, Value x, Value y, Value z);

  std::vector<Node> steps_;  // operands refer to earlier steps
  std::vector<double> numbers_;
  std::vector<Interval> ranges_;
};

}  // namespace caliper
