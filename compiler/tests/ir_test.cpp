#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>

#include "ir.hpp"

using caliper::evaluate;
using caliper::Graph;
using caliper::NodeId;
using caliper::Op;
using caliper::Point;
using Catch::Matchers::WithinAbs;

namespace {

// Distance to a sphere of the given radius centred on the origin.
NodeId sphere(Graph& graph, NodeId radius) {
  const NodeId x = graph.x();
  const NodeId y = graph.y();
  const NodeId z = graph.z();
  const NodeId squared = graph.binary(
      Op::Add, graph.binary(Op::Add, graph.binary(Op::Multiply, x, x), graph.binary(Op::Multiply, y, y)),
      graph.binary(Op::Multiply, z, z));
  return graph.binary(Op::Subtract, graph.unary(Op::Sqrt, squared), radius);
}

}  // namespace

TEST_CASE("identical subexpressions share one node") {
  Graph graph;
  const NodeId a = graph.binary(Op::Multiply, graph.x(), graph.y());
  const NodeId b = graph.binary(Op::Multiply, graph.x(), graph.y());
  CHECK(a == b);
  CHECK(graph.size() == 3);  // x, y, x*y
}

TEST_CASE("commutative operations ignore operand order") {
  Graph graph;
  CHECK(graph.binary(Op::Add, graph.x(), graph.y()) == graph.binary(Op::Add, graph.y(), graph.x()));
  CHECK(graph.binary(Op::Min, graph.x(), graph.y()) == graph.binary(Op::Min, graph.y(), graph.x()));
  CHECK(graph.binary(Op::Subtract, graph.x(), graph.y()) !=
        graph.binary(Op::Subtract, graph.y(), graph.x()));
}

TEST_CASE("operations on constants are folded") {
  Graph graph;
  const NodeId sum = graph.binary(Op::Add, graph.constant(2.0), graph.constant(3.0));
  CHECK(graph[sum].op == Op::Constant);
  CHECK(graph[sum].value == 5.0);
  CHECK(sum == graph.constant(5.0));

  const NodeId root = graph.unary(Op::Sqrt, graph.constant(16.0));
  CHECK(graph[root].value == 4.0);
}

TEST_CASE("operations that change nothing are dropped") {
  Graph graph;
  const NodeId x = graph.x();
  const NodeId zero = graph.constant(0.0);
  const NodeId one = graph.constant(1.0);

  CHECK(graph.binary(Op::Add, x, zero) == x);
  CHECK(graph.binary(Op::Add, zero, x) == x);
  CHECK(graph.binary(Op::Subtract, x, zero) == x);
  CHECK(graph.binary(Op::Multiply, x, one) == x);
  CHECK(graph.binary(Op::Multiply, one, x) == x);
  CHECK(graph.binary(Op::Divide, x, one) == x);

  // These do change the value, so they stay.
  CHECK(graph.binary(Op::Subtract, zero, x) != x);
  CHECK(graph.binary(Op::Divide, one, x) != x);
}

TEST_CASE("a folded NaN is stored once") {
  Graph graph;
  const NodeId a = graph.binary(Op::Divide, graph.constant(0.0), graph.constant(0.0));
  const NodeId b = graph.binary(Op::Divide, graph.constant(0.0), graph.constant(0.0));
  CHECK(a == b);
  CHECK(std::isnan(graph[a].value));
}

TEST_CASE("a sphere evaluates to its signed distance") {
  Graph graph;
  const NodeId root = sphere(graph, graph.constant(10.0));

  CHECK_THAT(evaluate(graph, root, Point{0, 0, 0}), WithinAbs(-10.0, 1e-12));  // centre
  CHECK_THAT(evaluate(graph, root, Point{10, 0, 0}), WithinAbs(0.0, 1e-12));   // surface
  CHECK_THAT(evaluate(graph, root, Point{0, 0, 25}), WithinAbs(15.0, 1e-12));  // outside
  CHECK_THAT(evaluate(graph, root, Point{3, 4, 0}), WithinAbs(-5.0, 1e-12));
}

TEST_CASE("parameters are supplied at evaluation time") {
  Graph graph;
  const NodeId root = sphere(graph, graph.parameter(0));

  const std::array small{5.0};
  const std::array large{20.0};
  CHECK_THAT(evaluate(graph, root, Point{10, 0, 0}, small), WithinAbs(5.0, 1e-12));
  CHECK_THAT(evaluate(graph, root, Point{10, 0, 0}, large), WithinAbs(-10.0, 1e-12));
}

TEST_CASE("every operation evaluates") {
  Graph graph;
  const NodeId x = graph.x();
  const NodeId y = graph.y();
  const Point point{-3.0, 4.0, 0.0};

  CHECK(evaluate(graph, graph.unary(Op::Negate, x), point) == 3.0);
  CHECK(evaluate(graph, graph.unary(Op::Abs, x), point) == 3.0);
  CHECK(evaluate(graph, graph.unary(Op::Sqrt, y), point) == 2.0);
  CHECK_THAT(evaluate(graph, graph.unary(Op::Sin, y), point), WithinAbs(std::sin(4.0), 1e-12));
  CHECK_THAT(evaluate(graph, graph.unary(Op::Cos, y), point), WithinAbs(std::cos(4.0), 1e-12));
  CHECK(evaluate(graph, graph.binary(Op::Add, x, y), point) == 1.0);
  CHECK(evaluate(graph, graph.binary(Op::Subtract, x, y), point) == -7.0);
  CHECK(evaluate(graph, graph.binary(Op::Multiply, x, y), point) == -12.0);
  CHECK(evaluate(graph, graph.binary(Op::Divide, y, x), point) == 4.0 / -3.0);
  CHECK(evaluate(graph, graph.binary(Op::Min, x, y), point) == -3.0);
  CHECK(evaluate(graph, graph.binary(Op::Max, x, y), point) == 4.0);
}
