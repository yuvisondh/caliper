#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

#include "parser.hpp"

using caliper::parse;
using caliper::Span;

namespace {

// Parses a program that must be valid and returns its tree as text.
std::string tree(std::string_view source) {
  const auto result = parse(source);
  REQUIRE(result.diagnostics.empty());
  return caliper::dump(result.ast, source);
}

}  // namespace

TEST_CASE("an empty program has no statements") {
  CHECK(tree("") == "");
  CHECK(tree("\n\n// only a comment\n") == "");
}

TEST_CASE("let bindings") {
  CHECK(tree("let wall = 2mm") == "(let wall 2mm)\n");
  CHECK(tree("let r: Length = 20mm") == "(let r : Length 20mm)\n");
}

TEST_CASE("param declarations") {
  CHECK(tree("param wall = 2mm in 1mm..5mm") == "(param wall 2mm 1mm 5mm)\n");
  CHECK(tree("param holes = 6 in 3..12") == "(param holes 6 3 12)\n");
}

TEST_CASE("export") { CHECK(tree("export a - b") == "(export (- a b))\n"); }

TEST_CASE("multiplication binds tighter than addition") {
  CHECK(tree("let x = a + b * c") == "(let x (+ a (* b c)))\n");
  CHECK(tree("let x = a * b + c") == "(let x (+ (* a b) c))\n");
}

TEST_CASE("intersection binds tighter than union and difference") {
  CHECK(tree("let x = a + b & c") == "(let x (+ a (& b c)))\n");
}

TEST_CASE("binary operators are left-associative") {
  CHECK(tree("let x = a - b - c") == "(let x (- (- a b) c))\n");
  CHECK(tree("let x = a / b / c") == "(let x (/ (/ a b) c))\n");
}

TEST_CASE("comparison and logic sit below arithmetic") {
  CHECK(tree("let x = a + 1 < b && c || d") == "(let x (|| (&& (< (+ a 1) b) c) d))\n");
}

TEST_CASE("unary operators bind tighter than binary ones") {
  CHECK(tree("let x = -a * b") == "(let x (* (- a) b))\n");
  CHECK(tree("let x = !a && b") == "(let x (&& (! a) b))\n");
  CHECK(tree("let x = --a") == "(let x (- (- a)))\n");
}

TEST_CASE("parentheses override precedence") {
  CHECK(tree("let x = (a + b) * c") == "(let x (* (+ a b) c))\n");
}

TEST_CASE("calls with named and positional arguments") {
  CHECK(tree("let c = cylinder(radius: 20mm, height: 60mm)") ==
        "(let c (call cylinder radius:20mm height:60mm))\n");
  CHECK(tree("let m = a.mirror(x)") == "(let m (call (. a mirror) x))\n");
  CHECK(tree("let s = sphere()") == "(let s (call sphere))\n");
  CHECK(tree("let s = f(a,)") == "(let s (call f a))\n");
}

TEST_CASE("method calls chain left to right") {
  CHECK(tree("let s = a.move(z: 2mm).rotate(z: 45deg)") ==
        "(let s (call (. (call (. a move) z:2mm) rotate) z:45deg))\n");
}

TEST_CASE("a call binds tighter than a unary operator") {
  CHECK(tree("let s = -a.scale(by: 2)") == "(let s (- (call (. a scale) by:2)))\n");
}

TEST_CASE("an expression continues across lines") {
  CHECK(tree("let s = a +\n  b") == "(let s (+ a b))\n");
  CHECK(tree("let s = a\n  .move(z: 1mm)\n  .rotate(z: 1deg)\nlet t = s") ==
        "(let s (call (. (call (. a move) z:1mm) rotate) z:1deg))\n(let t s)\n");
  CHECK(tree("let s = f(\n  a,\n  b\n)") == "(let s (call f a b))\n");
}

TEST_CASE("if is an expression") {
  CHECK(tree("let s = if a { b } else { c }") == "(let s (if a (block b) (block c)))\n");
  CHECK(tree("let s = if a { b } else if c { d } else { e }") ==
        "(let s (if a (block b) (if c (block d) (block e))))\n");
}

TEST_CASE("for comprehensions") {
  CHECK(tree("let d = union(for i in 0..n => hole.rotate(z: i * 60deg))") ==
        "(let d (call union (for i 0 n (call (. hole rotate) z:(* i 60deg)))))\n");
}

TEST_CASE("functions") {
  CHECK(tree("fn id(s: Shape) -> Shape { s }") == "(fn id (s:Shape) Shape (block s))\n");
  CHECK(tree("fn tube(r: Length, h: Length) -> Shape {\n"
             "  let outer = cylinder(radius: r, height: h)\n"
             "  let inner = cylinder(radius: r - 1mm, height: h)\n"
             "\n"
             "  outer - inner\n"
             "}") ==
        "(fn tube (r:Length h:Length) Shape (block "
        "(let outer (call cylinder radius:r height:h)) "
        "(let inner (call cylinder radius:(- r 1mm) height:h)) "
        "(- outer inner)))\n");
}

TEST_CASE("the example from the syntax document parses") {
  const std::string_view source = R"(// A cup with six drain holes.
param wall = 2mm in 1mm..5mm
param holes = 6 in 3..12

fn tube(radius: Length, height: Length, wall: Length) -> Shape {
  let outer = cylinder(radius: radius, height: height)
  let inner = cylinder(radius: radius - wall, height: height).move(z: wall)
  outer - inner
}

let hole = cylinder(radius: 1.5mm, height: 10mm).move(x: 12mm, z: -1mm)
let drain = union(for i in 0..holes => hole.rotate(z: i * 360deg / holes))

export tube(radius: 20mm, height: 60mm, wall: wall) - drain
)";
  const auto result = parse(source);
  CHECK(result.diagnostics.empty());
  CHECK(result.ast.top_level.size() == 6);
}

TEST_CASE("statement spans cover the whole statement") {
  const auto result = parse("\nlet a = 1 + 2\n");
  REQUIRE(result.ast.top_level.size() == 1);
  CHECK(result.ast.stmts[result.ast.top_level[0]].span == Span{1, 14});
}

TEST_CASE("a missing expression is reported where it should be") {
  const auto result = parse("let a =\nlet b = 2");
  REQUIRE(result.diagnostics.size() == 1);
  CHECK(result.diagnostics[0].code == "E0101");
  CHECK(result.diagnostics[0].message == "expected an expression, found the end of the line");
  CHECK(result.diagnostics[0].span == Span{7, 8});
}

TEST_CASE("one bad statement does not hide the next") {
  const std::string_view source = "let = 1\nlet b = 2\nlet 3\nlet d = 4";
  const auto result = parse(source);
  REQUIRE(result.diagnostics.size() == 2);
  CHECK(result.diagnostics[0].message == "expected a name, found '='");
  CHECK(result.diagnostics[1].message == "expected a name, found a number");
  CHECK(caliper::dump(result.ast, source) == "(let b 2)\n(let d 4)\n");
}

TEST_CASE("trailing tokens after a statement are reported") {
  const auto result = parse("let a = 1 2");
  REQUIRE(result.diagnostics.size() == 1);
  CHECK(result.diagnostics[0].message == "expected the end of the line, found a number");
}

TEST_CASE("an expression at the top level is not a statement") {
  const auto result = parse("sphere(radius: 1mm)\nlet a = 1");
  REQUIRE(result.diagnostics.size() == 1);
  CHECK(result.diagnostics[0].code == "E0102");
  CHECK(result.ast.top_level.size() == 1);
}

TEST_CASE("unbalanced input terminates with errors") {
  CHECK_FALSE(parse("}").diagnostics.empty());
  CHECK_FALSE(parse("let a = (1").diagnostics.empty());
  CHECK_FALSE(parse("let a = f(1").diagnostics.empty());
  CHECK_FALSE(parse("fn f() -> Shape {").diagnostics.empty());
  CHECK_FALSE(parse("let a = if b { c }").diagnostics.empty());
  CHECK_FALSE(parse("let a = for").diagnostics.empty());
}

TEST_CASE("lexer errors are carried through") {
  const auto result = parse("let a = 5furlongs");
  REQUIRE(result.diagnostics.size() == 1);
  CHECK(result.diagnostics[0].code == "E0002");
}

TEST_CASE("pathological nesting is rejected, not crashed on") {
  const std::string parens = "let a = " + std::string(100000, '(');
  CHECK_FALSE(parse(parens).diagnostics.empty());

  const std::string negations = "let a = " + std::string(100000, '-') + "1";
  CHECK_FALSE(parse(negations).diagnostics.empty());

  std::string chain = "let a = ";
  for (int i = 0; i < 20000; ++i) chain += "if a { b } else ";
  chain += "{ c }";
  CHECK_FALSE(parse(chain).diagnostics.empty());
}
