#include "tape.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <type_traits>

namespace caliper {
namespace {

constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr Interval kAnything{-kInfinity, kInfinity};

// The interval spanned by some values. An undefined value such as infinity minus
// infinity says nothing about the range, so the answer is then "anything".
Interval span_of(std::initializer_list<double> values) {
  Interval result{kInfinity, -kInfinity};
  for (const double value : values) {
    if (std::isnan(value)) return kAnything;
    result.low = std::min(result.low, value);
    result.high = std::max(result.high, value);
  }
  return result;
}

bool has_two_operands(Op op) { return op >= Op::Add; }
bool has_operands(Op op) { return op >= Op::Negate; }

}  // namespace

Interval apply(Op op, Interval a, Interval b) {
  switch (op) {
    case Op::Negate:
      return {-a.high, -a.low};
    case Op::Abs:
      if (a.low >= 0.0) return a;
      if (a.high <= 0.0) return {-a.high, -a.low};
      return {0.0, std::max(-a.low, a.high)};
    case Op::Sqrt:
      return {std::sqrt(std::max(a.low, 0.0)), std::sqrt(std::max(a.high, 0.0))};
    case Op::Sin:
    case Op::Cos:
      // Angles come from constants and parameters, so they are single values in practice.
      if (a.low == a.high) return span_of({apply(op, a.low)});
      return {-1.0, 1.0};
    case Op::Add:
      return span_of({a.low + b.low, a.high + b.high});
    case Op::Subtract:
      return span_of({a.low - b.high, a.high - b.low});
    case Op::Multiply:
      return span_of({a.low * b.low, a.low * b.high, a.high * b.low, a.high * b.high});
    case Op::Divide:
      if (b.low <= 0.0 && b.high >= 0.0) return kAnything;
      return span_of({a.low / b.low, a.low / b.high, a.high / b.low, a.high / b.high});
    case Op::Min:
      return {std::min(a.low, b.low), std::min(a.high, b.high)};
    case Op::Max:
      return {std::max(a.low, b.low), std::max(a.high, b.high)};
    default:
      return kAnything;
  }
}

Tape::Tape(const Graph& graph, NodeId root, std::span<const double> parameters) {
  std::vector<Node> steps;
  steps.reserve(root + 1);
  for (NodeId id = 0; id <= root; ++id) {
    Node step = graph[id];
    if (step.op == Op::Parameter) step = {Op::Constant, 0, 0, parameters[step.parameter]};

    // A step that depends only on constants and parameters has the same value at every
    // point, so work it out now.
    if (has_operands(step.op) && steps[step.a].op == Op::Constant &&
        (!has_two_operands(step.op) || steps[step.b].op == Op::Constant)) {
      step = {Op::Constant, 0, 0, apply(step.op, steps[step.a].value, steps[step.b].value)};
    }
    steps.push_back(step);
  }
  keep_used(steps, root);
}

void Tape::keep_used(const std::vector<Node>& steps, NodeId result) {
  // Operands always come before the steps that use them, so one backwards pass finds
  // everything the result needs.
  std::vector<bool> used(result + 1, false);
  used[result] = true;
  for (NodeId i = result + 1; i-- > 0;) {
    if (!used[i]) continue;
    if (has_operands(steps[i].op)) used[steps[i].a] = true;
    if (has_two_operands(steps[i].op)) used[steps[i].b] = true;
  }

  std::vector<NodeId> moved_to(result + 1, 0);
  for (NodeId i = 0; i <= result; ++i) {
    if (!used[i]) continue;
    Node step = steps[i];
    if (has_operands(step.op)) step.a = moved_to[step.a];
    if (has_two_operands(step.op)) step.b = moved_to[step.b];
    moved_to[i] = static_cast<NodeId>(steps_.size());
    steps_.push_back(step);
    numbers_.push_back(step.value);
    ranges_.push_back({step.value, step.value});
  }
}

Tape Tape::simplified() const {
  std::vector<Node> steps = steps_;
  std::vector<NodeId> same_as(steps.size());  // an earlier step with the same value
  for (NodeId i = 0; i < steps.size(); ++i) {
    same_as[i] = i;
    Node& step = steps[i];
    if (ranges_[i].low == ranges_[i].high) {
      step = {Op::Constant, 0, 0, ranges_[i].low};
      continue;
    }
    if (!has_operands(step.op)) continue;
    step.a = same_as[step.a];
    if (!has_two_operands(step.op)) continue;
    step.b = same_as[step.b];

    const Interval a = ranges_[step.a];
    const Interval b = ranges_[step.b];
    const auto is_zero = [](Interval range) { return range.low == 0.0 && range.high == 0.0; };
    const bool a_is_smaller = a.high <= b.low;
    const bool b_is_smaller = b.high <= a.low;
    if (step.op == Op::Min && (a_is_smaller || b_is_smaller)) {
      same_as[i] = a_is_smaller ? step.a : step.b;
    } else if (step.op == Op::Max && (a_is_smaller || b_is_smaller)) {
      same_as[i] = a_is_smaller ? step.b : step.a;
    } else if ((step.op == Op::Add || step.op == Op::Subtract) && is_zero(b)) {
      same_as[i] = step.a;
    }
  }
  Tape shorter;
  shorter.keep_used(steps, same_as.back());
  return shorter;
}

template <typename Value>
Value Tape::run(std::vector<Value>& values, Value x, Value y, Value z) {
  for (std::size_t i = 0; i < steps_.size(); ++i) {
    const Node& step = steps_[i];
    switch (step.op) {
      case Op::Constant:
        break;  // filled in by the constructor
      case Op::X:
        values[i] = x;
        break;
      case Op::Y:
        values[i] = y;
        break;
      case Op::Z:
        values[i] = z;
        break;
      case Op::Multiply:
        // A square is never negative, which the general rule cannot know.
        if constexpr (std::is_same_v<Value, Interval>) {
          if (step.a == step.b) {
            const Interval size = apply(Op::Abs, values[step.a]);
            values[i] = {size.low * size.low, size.high * size.high};
            break;
          }
        }
        [[fallthrough]];
      default:
        values[i] = apply(step.op, values[step.a], values[step.b]);
        break;
    }
  }
  return values.back();
}

double Tape::at(Point point) { return run(numbers_, point.x, point.y, point.z); }

Interval Tape::over(Point low, Point high) {
  return run(ranges_, Interval{low.x, high.x}, Interval{low.y, high.y}, Interval{low.z, high.z});
}

}  // namespace caliper
