#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <limits>

#include "compile.hpp"
#include "wgsl.hpp"

using caliper::emit_wgsl;
using caliper::Graph;
using caliper::NodeId;
using caliper::Op;
using Catch::Matchers::ContainsSubstring;

TEST_CASE("each node becomes one statement") {
  Graph graph;
  const NodeId x = graph.x();
  const NodeId squared = graph.binary(Op::Multiply, x, x);
  // Separate statements: the order in which a call's arguments are evaluated is up to
  // the compiler, and node ids follow creation order.
  const NodeId length = graph.unary(Op::Sqrt, squared);
  const NodeId radius = graph.constant(10);
  const NodeId root = graph.binary(Op::Subtract, length, radius);

  CHECK(emit_wgsl(graph, root) ==
        "fn caliper_sdf(p: vec3f) -> f32 {\n"
        "  let v1 = p.x * p.x;\n"
        "  let v2 = sqrt(v1);\n"
        "  let v4 = v2 - 10.0;\n"
        "  return v4;\n"
        "}\n");
}

TEST_CASE("a root that is a leaf is returned directly") {
  Graph graph;
  CHECK(emit_wgsl(graph, graph.constant(2.5)) ==
        "fn caliper_sdf(p: vec3f) -> f32 {\n  return 2.5;\n}\n");
}

TEST_CASE("parameters are read through caliper_param") {
  Graph graph;
  const NodeId y = graph.y();
  const NodeId parameter = graph.parameter(3);
  const NodeId root = graph.binary(Op::Add, y, parameter);
  CHECK_THAT(emit_wgsl(graph, root), ContainsSubstring("let v2 = p.y + caliper_param(3u);"));
}

TEST_CASE("nodes the root does not use are left out") {
  Graph graph;
  graph.binary(Op::Multiply, graph.x(), graph.y());  // unused
  const NodeId root = graph.unary(Op::Abs, graph.z());

  const std::string shader = emit_wgsl(graph, root);
  CHECK_THAT(shader, !ContainsSubstring("p.x"));
  CHECK_THAT(shader, ContainsSubstring("abs(p.z)"));
}

TEST_CASE("every operation has a WGSL spelling") {
  Graph graph;
  const NodeId x = graph.x();
  const NodeId y = graph.y();
  CHECK_THAT(emit_wgsl(graph, graph.unary(Op::Negate, x)), ContainsSubstring("= -p.x;"));
  CHECK_THAT(emit_wgsl(graph, graph.unary(Op::Sin, x)), ContainsSubstring("= sin(p.x);"));
  CHECK_THAT(emit_wgsl(graph, graph.unary(Op::Cos, x)), ContainsSubstring("= cos(p.x);"));
  CHECK_THAT(emit_wgsl(graph, graph.binary(Op::Divide, x, y)), ContainsSubstring("= p.x / p.y;"));
  CHECK_THAT(emit_wgsl(graph, graph.binary(Op::Min, x, y)), ContainsSubstring("= min(p.x, p.y);"));
  CHECK_THAT(emit_wgsl(graph, graph.binary(Op::Max, x, y)), ContainsSubstring("= max(p.x, p.y);"));
}

TEST_CASE("constants are always valid f32 literals") {
  Graph graph;
  const double infinity = std::numeric_limits<double>::infinity();
  CHECK_THAT(emit_wgsl(graph, graph.constant(3)), ContainsSubstring("return 3.0;"));
  CHECK_THAT(emit_wgsl(graph, graph.constant(-0.25)), ContainsSubstring("return -0.25;"));
  CHECK_THAT(emit_wgsl(graph, graph.constant(infinity)), ContainsSubstring("return 1e+30;"));
  CHECK_THAT(emit_wgsl(graph, graph.constant(-infinity)), ContainsSubstring("return -1e+30;"));
  CHECK_THAT(emit_wgsl(graph, graph.constant(1e-12)), ContainsSubstring("return 1e-12;"));
}

TEST_CASE("a compiled program emits a shader") {
  const caliper::Program program =
      caliper::compile("param r = 5mm in 1mm..9mm\nexport sphere(radius: r) + box(x: 1mm, y: 1mm, z: 1mm)");
  REQUIRE(program.root.has_value());

  const std::string shader = emit_wgsl(program.graph, *program.root);
  CHECK_THAT(shader, ContainsSubstring("fn caliper_sdf(p: vec3f) -> f32 {"));
  CHECK_THAT(shader, ContainsSubstring("caliper_param(0u)"));
  CHECK_THAT(shader, ContainsSubstring("return v"));
}
