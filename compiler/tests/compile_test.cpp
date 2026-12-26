#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

#include "compile.hpp"

using caliper::compile;
using caliper::Point;
using caliper::Program;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kTolerance = 1e-9;

// Compiles a program that must be valid.
Program valid(std::string_view source) {
  Program program = compile(source);
  for (const caliper::Diagnostic& diagnostic : program.diagnostics) {
    UNSCOPED_INFO(diagnostic.message);
  }
  REQUIRE(program.diagnostics.empty());
  REQUIRE(program.root.has_value());
  return program;
}

// Signed distance from a point to the program's exported shape, with default parameters.
double distance(const Program& program, Point point) {
  std::vector<double> values;
  for (const caliper::Parameter& parameter : program.parameters) {
    values.push_back(parameter.default_value);
  }
  return caliper::evaluate(program.graph, *program.root, point, values);
}

double distance(std::string_view source, Point point) { return distance(valid(source), point); }

// The message of the only error a program produces.
std::string error(std::string_view source) {
  const Program program = compile(source);
  REQUIRE(program.diagnostics.size() == 1);
  CHECK_FALSE(program.root.has_value());
  return program.diagnostics[0].message;
}

}  // namespace

// --- Primitives ---------------------------------------------------------------

TEST_CASE("a sphere is centred on the origin") {
  const Program program = valid("export sphere(radius: 10mm)");
  CHECK_THAT(distance(program, {0, 0, 0}), WithinAbs(-10.0, kTolerance));
  CHECK_THAT(distance(program, {10, 0, 0}), WithinAbs(0.0, kTolerance));
  CHECK_THAT(distance(program, {0, 0, -25}), WithinAbs(15.0, kTolerance));
}

TEST_CASE("units are converted to millimetres") {
  CHECK_THAT(distance("export sphere(radius: 1cm)", {0, 0, 0}), WithinAbs(-10.0, kTolerance));
  CHECK_THAT(distance("export sphere(radius: 1in)", {0, 0, 0}), WithinAbs(-25.4, kTolerance));
  CHECK_THAT(distance("export sphere(radius: 0.5m)", {0, 0, 0}), WithinAbs(-500.0, kTolerance));
}

TEST_CASE("a box is centred in x and y and sits on z = 0") {
  const Program program = valid("export box(x: 40mm, y: 30mm, z: 10mm)");
  CHECK_THAT(distance(program, {0, 0, 5}), WithinAbs(-5.0, kTolerance));    // middle
  CHECK_THAT(distance(program, {0, 0, 0}), WithinAbs(0.0, kTolerance));     // bottom face
  CHECK_THAT(distance(program, {0, 0, 12}), WithinAbs(2.0, kTolerance));    // above
  CHECK_THAT(distance(program, {0, 0, -3}), WithinAbs(3.0, kTolerance));    // below
  CHECK_THAT(distance(program, {21, 0, 5}), WithinAbs(1.0, kTolerance));    // beside in x
  CHECK_THAT(distance(program, {0, -17, 5}), WithinAbs(2.0, kTolerance));   // beside in y
  CHECK_THAT(distance(program, {23, 19, 5}), WithinAbs(5.0, kTolerance));   // off an edge: 3-4-5
}

TEST_CASE("a cylinder stands on z = 0 along the z axis") {
  const Program program = valid("export cylinder(radius: 5mm, height: 10mm)");
  CHECK_THAT(distance(program, {0, 0, 5}), WithinAbs(-5.0, kTolerance));
  CHECK_THAT(distance(program, {0, 0, -1}), WithinAbs(1.0, kTolerance));
  CHECK_THAT(distance(program, {0, 0, 11}), WithinAbs(1.0, kTolerance));
  CHECK_THAT(distance(program, {6, 0, 5}), WithinAbs(1.0, kTolerance));
  CHECK_THAT(distance(program, {8, 0, 14}), WithinAbs(5.0, kTolerance));  // off the rim: 3-4-5
}

// --- Combining ------------------------------------------------------------------

TEST_CASE("shapes combine with +, - and &") {
  const std::string two_spheres =
      "let a = sphere(radius: 10mm)\n"
      "let b = sphere(radius: 10mm).move(x: 12mm)\n";

  // (6, 0, 0) is inside both; (-5, 0, 0) is only in a; (17, 0, 0) is only in b.
  CHECK(distance(two_spheres + "export a + b", {6, 0, 0}) < 0);
  CHECK(distance(two_spheres + "export a + b", {-5, 0, 0}) < 0);
  CHECK(distance(two_spheres + "export a + b", {17, 0, 0}) < 0);

  CHECK(distance(two_spheres + "export a - b", {6, 0, 0}) > 0);
  CHECK(distance(two_spheres + "export a - b", {-5, 0, 0}) < 0);
  CHECK(distance(two_spheres + "export a - b", {17, 0, 0}) > 0);

  CHECK(distance(two_spheres + "export a & b", {6, 0, 0}) < 0);
  CHECK(distance(two_spheres + "export a & b", {-5, 0, 0}) > 0);
  CHECK(distance(two_spheres + "export a & b", {17, 0, 0}) > 0);
}

TEST_CASE("union takes a list of shapes") {
  const Program program = valid(
      "let s = sphere(radius: 1mm)\n"
      "export union(s, s.move(x: 10mm), s.move(x: 20mm))");
  CHECK(distance(program, {0, 0, 0}) < 0);
  CHECK(distance(program, {10, 0, 0}) < 0);
  CHECK(distance(program, {20, 0, 0}) < 0);
  CHECK(distance(program, {5, 0, 0}) > 0);
}

TEST_CASE("blend rounds the seam between two shapes") {
  const std::string shapes =
      "let a = sphere(radius: 10mm)\n"
      "let b = sphere(radius: 10mm).move(x: 15mm)\n";
  const Point seam{7.5, 8, 0};  // above the crease where the spheres meet

  const double sharp = distance(shapes + "export a + b", seam);
  const double rounded = distance(shapes + "export a.blend(b, radius: 4mm)", seam);
  CHECK(rounded < sharp);

  // Away from the seam, blending changes nothing.
  CHECK_THAT(distance(shapes + "export a.blend(b, radius: 4mm)", {-10, 0, 0}),
             WithinAbs(0.0, kTolerance));

  // A radius of zero is an ordinary union.
  CHECK_THAT(distance(shapes + "export a.blend(b, radius: 0mm)", seam),
             WithinAbs(sharp, kTolerance));
}

// --- Transforms -----------------------------------------------------------------

TEST_CASE("move shifts a shape") {
  const Program program = valid("export sphere(radius: 2mm).move(x: 10mm, z: -5mm)");
  CHECK_THAT(distance(program, {10, 0, -5}), WithinAbs(-2.0, kTolerance));
  CHECK_THAT(distance(program, {0, 0, 0}), WithinAbs(std::sqrt(125.0) - 2.0, kTolerance));
}

TEST_CASE("rotate turns a shape about an axis") {
  const std::string ball = "let ball = sphere(radius: 1mm)";

  // A quarter turn about z carries +x to +y.
  CHECK_THAT(distance(ball + ".move(x: 10mm)\nexport ball.rotate(z: 90deg)", {0, 10, 0}),
             WithinAbs(-1.0, kTolerance));
  // About x: +y to +z.
  CHECK_THAT(distance(ball + ".move(y: 10mm)\nexport ball.rotate(x: 90deg)", {0, 0, 10}),
             WithinAbs(-1.0, kTolerance));
  // About y: +z to +x.
  CHECK_THAT(distance(ball + ".move(z: 10mm)\nexport ball.rotate(y: 90deg)", {10, 0, 0}),
             WithinAbs(-1.0, kTolerance));
}

TEST_CASE("rotations given together apply in x, y, z order") {
  // +y -> (x by 90deg) -> +z -> (y by 90deg) -> +x
  CHECK_THAT(distance("export sphere(radius: 1mm).move(y: 10mm).rotate(x: 90deg, y: 90deg)",
                      {10, 0, 0}),
             WithinAbs(-1.0, kTolerance));
}

TEST_CASE("scale resizes a shape about the origin") {
  const Program program = valid("export sphere(radius: 5mm).scale(by: 3)");
  CHECK_THAT(distance(program, {0, 0, 0}), WithinAbs(-15.0, kTolerance));
  CHECK_THAT(distance(program, {15, 0, 0}), WithinAbs(0.0, kTolerance));
}

// --- Values, functions and control flow -----------------------------------------

TEST_CASE("arithmetic follows units") {
  CHECK_THAT(distance("let r = 2 * 3mm + 4mm\nexport sphere(radius: r)", {0, 0, 0}),
             WithinAbs(-10.0, kTolerance));
  CHECK_THAT(distance("let ratio = 30mm / 10mm\nexport sphere(radius: ratio * 1mm)", {0, 0, 0}),
             WithinAbs(-3.0, kTolerance));
  CHECK_THAT(distance("let area: Area = 4mm * 5mm\nexport sphere(radius: area / 2mm)", {0, 0, 0}),
             WithinAbs(-10.0, kTolerance));
}

TEST_CASE("functions take named arguments and can use top-level bindings") {
  const Program program = valid(
      "let gap = 1mm\n"
      "fn shell(outer: Length) -> Shape {\n"
      "  let inner = outer - gap\n"
      "  sphere(radius: outer) - sphere(radius: inner)\n"
      "}\n"
      "export shell(outer: 10mm)");
  CHECK(distance(program, {9.5, 0, 0}) < 0);  // inside the 1mm wall
  CHECK(distance(program, {5, 0, 0}) > 0);    // in the hollow
}

TEST_CASE("a function can be used before it is defined") {
  CHECK_THAT(distance("export ball(r: 3mm)\nfn ball(r: Length) -> Shape { sphere(radius: r) }",
                      {0, 0, 0}),
             WithinAbs(-3.0, kTolerance));
}

TEST_CASE("a block's bindings do not leak") {
  CHECK(error("let s = { let r = 1mm\n sphere(radius: r) }\nexport sphere(radius: r)") ==
        "unknown name 'r'");
}

TEST_CASE("a function cannot see its caller's local bindings") {
  CHECK(error("fn f() -> Shape { sphere(radius: hidden) }\n"
              "fn g() -> Shape {\n  let hidden = 1mm\n  f()\n}\n"
              "export g()") == "unknown name 'hidden'");
}

TEST_CASE("if chooses a branch while compiling") {
  CHECK_THAT(distance("let big = true\nexport sphere(radius: if big { 9mm } else { 1mm })",
                      {0, 0, 0}),
             WithinAbs(-9.0, kTolerance));
  CHECK_THAT(distance("export sphere(radius: if 2mm > 1cm { 9mm } else { 1mm })", {0, 0, 0}),
             WithinAbs(-1.0, kTolerance));
}

TEST_CASE("a for loop unions one shape per step") {
  const Program program = valid(
      "let post = sphere(radius: 1mm).move(x: 10mm)\n"
      "export union(for i in 0..4 => post.rotate(z: i * 90deg))");
  CHECK_THAT(distance(program, {10, 0, 0}), WithinAbs(-1.0, kTolerance));
  CHECK_THAT(distance(program, {0, 10, 0}), WithinAbs(-1.0, kTolerance));
  CHECK_THAT(distance(program, {-10, 0, 0}), WithinAbs(-1.0, kTolerance));
  CHECK_THAT(distance(program, {0, -10, 0}), WithinAbs(-1.0, kTolerance));
  CHECK(distance(program, {7, 7, 0}) > 0);
}

TEST_CASE("an empty loop produces an empty shape") {
  CHECK(distance("export sphere(radius: 1mm) + union(for i in 0..0 => sphere(radius: 9mm))",
                 {5, 0, 0}) > 0);
}

// --- Parameters -----------------------------------------------------------------

TEST_CASE("a param stays adjustable after compiling") {
  const Program program = valid("param r = 5mm in 1mm..20mm\nexport sphere(radius: r)");
  REQUIRE(program.parameters.size() == 1);
  CHECK(program.parameters[0].name == "r");
  CHECK(program.parameters[0].default_value == 5.0);
  CHECK(program.parameters[0].low == 1.0);
  CHECK(program.parameters[0].high == 20.0);
  CHECK(program.parameters[0].dimension == caliper::kLength);
  CHECK_FALSE(program.parameters[0].structural);

  // The same compiled graph gives a different shape for a different value.
  const std::array wide{12.0};
  CHECK_THAT(caliper::evaluate(program.graph, *program.root, {0, 0, 0}, wide),
             WithinAbs(-12.0, kTolerance));
}

TEST_CASE("a param that controls a loop is structural") {
  const std::string_view source =
      "param count = 2 in 1..8\n"
      "param size = 1mm in 1mm..3mm\n"
      "let dot = sphere(radius: size)\n"
      "export union(for i in 0..count => dot.move(x: i * 10mm))";

  const Program program = valid(source);
  CHECK(program.parameters[0].structural);
  CHECK_FALSE(program.parameters[1].structural);
  CHECK(distance(program, {10, 0, 0}) < 0);
  CHECK(distance(program, {30, 0, 0}) > 0);  // only two dots by default

  // Compiling again with count = 4 adds the extra dots.
  const std::array values{4.0, 1.0};
  const Program more = compile(source, values);
  REQUIRE(more.root.has_value());
  CHECK(caliper::evaluate(more.graph, *more.root, {30, 0, 0}, values) < 0);
}

// --- The example programs -------------------------------------------------------

TEST_CASE("the cup example is a hollow cup with drain holes") {
  const Program program = valid(R"(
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
)");

  CHECK(distance(program, {19, 0, 30}) < 0);   // in the side wall
  CHECK(distance(program, {0, 0, 30}) > 0);    // in the hollow
  CHECK(distance(program, {0, 0, 1}) < 0);     // in the floor
  CHECK(distance(program, {12, 0, 1}) > 0);    // in a drain hole
  CHECK(distance(program, {-12, 0, 1}) > 0);   // in the opposite drain hole
  CHECK(distance(program, {25, 0, 30}) > 0);   // outside

  CHECK_FALSE(program.parameters[0].structural);  // wall
  CHECK(program.parameters[1].structural);        // holes
}

// --- Errors ---------------------------------------------------------------------

TEST_CASE("adding a length to an angle is an error") {
  const Program program = compile("export sphere(radius: 20mm + 45deg)");
  REQUIRE(program.diagnostics.size() == 1);
  CHECK(program.diagnostics[0].code == "E0201");
  CHECK(program.diagnostics[0].message == "cannot add Length and Angle");
  CHECK(program.diagnostics[0].span == caliper::Span{22, 34});
  CHECK(program.diagnostics[0].help == "both sides must measure the same kind of thing");
}

TEST_CASE("operators report the types they cannot combine") {
  CHECK(error("export sphere(radius: 1mm - 2)") == "cannot subtract Number from Length");
  CHECK(error("export sphere(radius: 1mm) + 2mm") == "cannot add Shape and Length");
  CHECK(error("export sphere(radius: 1mm & 2mm)") == "cannot use '&' with Length and Length");
  CHECK(error("let a = 1mm < 2deg\nexport sphere(radius: 1mm)") ==
        "cannot use '<' with Length and Angle");
  CHECK(error("export -sphere(radius: 1mm)") == "cannot use '-' on Shape");
}

TEST_CASE("an argument of the wrong type is an error") {
  CHECK(error("export sphere(radius: 45deg)") == "expected Length for 'radius', found Angle");
  CHECK(error("export sphere(radius: 2mm * 3mm)") == "expected Length for 'radius', found Area");
  CHECK(error("export sphere(radius: 1mm).scale(by: 2mm)") ==
        "expected Number for 'by', found Length");
}

TEST_CASE("argument mistakes are reported") {
  CHECK(error("export sphere()") == "'sphere' is missing the argument 'radius'");
  CHECK(error("export sphere(10mm)") == "'sphere' takes its arguments by name");
  CHECK(error("export sphere(radius: 1mm, colour: 2)") == "'sphere' has no argument 'colour'");
  CHECK(error("export sphere(radius: 1mm, radius: 2mm)") == "argument 'radius' is given twice");
  CHECK(error("export sphere(radius: 1mm).blend(radius: 1mm)") ==
        "'blend' is missing the shape to blend with");
}

TEST_CASE("unknown names, functions and methods are reported") {
  CHECK(error("export sphere(radius: r)") == "unknown name 'r'");
  CHECK(error("export spear(radius: 1mm)") == "unknown function 'spear'");
  CHECK(error("let r = 1mm\nexport r(radius: 1mm)") == "'r' is not a function");
  CHECK(error("export sphere(radius: 1mm).twist(z: 1deg)") == "a Shape has no method 'twist'");
  CHECK(error("let r = 1mm\nexport r.move(x: 1mm)") == "Length has no method 'move'");
  CHECK(error("fn f() -> Shape { sphere(radius: 1mm) }\nexport f") == "'f' is a function");
}

TEST_CASE("declared types are checked") {
  CHECK(error("let r: Angle = 2mm\nexport sphere(radius: 1mm)") ==
        "'r' is declared as Angle, but its value is Length");
  CHECK(error("let r: Distance = 2mm\nexport sphere(radius: 1mm)") == "unknown type 'Distance'");
  CHECK(error("fn f() -> Length { sphere(radius: 1mm) }\nexport f()") ==
        "function 'f' is declared to return Length, but its body produces Shape");
  CHECK(error("fn f(r: Length) -> Shape { sphere(radius: r) }\nexport f(r: 1deg)") ==
        "expected Length for 'r', found Angle");
}

TEST_CASE("export mistakes are reported") {
  CHECK(error("let a = 1mm") == "the program has no 'export'");
  CHECK(error("export 5mm") == "'export' needs a Shape, found Length");
  CHECK(error("export sphere(radius: 1mm)\nexport sphere(radius: 2mm)") ==
        "a program can only have one 'export'");
}

TEST_CASE("redefining a name is an error") {
  CHECK(error("let a = 1mm\nlet a = 2mm\nexport sphere(radius: a)") == "'a' is already defined");
}

TEST_CASE("recursion is rejected") {
  CHECK(error("fn f() -> Shape { f() }\nexport f()") == "function 'f' calls itself");
  CHECK(error("fn f() -> Shape { g() }\nfn g() -> Shape { f() }\nexport f()") ==
        "function 'f' calls itself");
}

TEST_CASE("loop mistakes are reported") {
  CHECK(error("export union(for i in 0..2.5 => sphere(radius: 1mm))") ==
        "a loop range must use whole numbers");
  CHECK(error("export union(for i in 0mm..3mm => sphere(radius: 1mm))") ==
        "a loop range must use whole numbers");
  CHECK(error("export union(for i in 0..1000000 => sphere(radius: 1mm))") ==
        "a loop cannot repeat more than 10000 times");
  CHECK(error("export union(for i in 0..3 => i)") ==
        "each step of a union must be a Shape, found Number");
  CHECK(error("let a = for i in 0..3 => i\nexport sphere(radius: 1mm)") ==
        "a 'for' can only be used inside union(...)");
}

TEST_CASE("param mistakes are reported") {
  CHECK(error("param r = 5mm in 1deg..9deg\nexport sphere(radius: 1mm)") ==
        "the range of 'r' must be in the same units as its default");
  CHECK(error("param r = 50mm in 1mm..9mm\nexport sphere(radius: 1mm)") ==
        "the default of 'r' is outside its range");
  CHECK(error("param a = 1mm in 1mm..9mm\nparam b = a in 1mm..9mm\nexport sphere(radius: 1mm)") ==
        "a param's default must be a plain value");
}

TEST_CASE("one mistake produces one error") {
  // `r` fails once; everything computed from it stays quiet.
  CHECK(error("let r = 1mm + 1deg\nlet s = sphere(radius: r * 2)\nexport s.move(x: r)") ==
        "cannot add Length and Angle");
}

TEST_CASE("a program with syntax errors is not evaluated") {
  const Program program = compile("let a = \nexport sphere(radius: a)");
  REQUIRE(program.diagnostics.size() == 1);
  CHECK(program.diagnostics[0].code == "E0101");
}

// --- More solids ----------------------------------------------------------------

TEST_CASE("a torus lies flat around the origin") {
  const Program program = valid("export torus(ring: 20mm, tube: 5mm)");
  CHECK_THAT(distance(program, {20, 0, 0}), WithinAbs(-5.0, kTolerance));  // centre of the tube
  CHECK_THAT(distance(program, {0, 0, 0}), WithinAbs(15.0, kTolerance));   // in the hole
  CHECK_THAT(distance(program, {0, 25, 0}), WithinAbs(0.0, kTolerance));   // outer edge
  CHECK_THAT(distance(program, {20, 0, 8}), WithinAbs(3.0, kTolerance));   // above the tube
}

TEST_CASE("a cone stands on z = 0 and narrows upwards") {
  const Program pointed = valid("export cone(radius: 10mm, height: 20mm)");
  CHECK(distance(pointed, {0, 0, 1}) < 0);
  CHECK(distance(pointed, {9, 0, 1}) < 0);
  CHECK(distance(pointed, {9, 0, 10}) > 0);  // the side has moved in by half way up
  CHECK(distance(pointed, {4, 0, 10}) < 0);
  CHECK_THAT(distance(pointed, {0, 0, 20}), WithinAbs(0.0, kTolerance));  // the tip
  CHECK(distance(pointed, {0, 0, 21}) > 0);
  CHECK(distance(pointed, {0, 0, -1}) > 0);

  const Program flat = valid("export cone(radius: 10mm, height: 20mm, top: 6mm)");
  CHECK(distance(flat, {5, 0, 19}) < 0);  // still wide near the top
  CHECK_THAT(distance(flat, {0, 0, 20}), WithinAbs(0.0, kTolerance));
}

TEST_CASE("rounding edges keeps the overall size") {
  const std::string sharp = "export box(x: 20mm, y: 20mm, z: 20mm)";
  const std::string round = "export box(x: 20mm, y: 20mm, z: 20mm, round: 4mm)";

  // Faces stay where they were.
  CHECK_THAT(distance(round, {10, 0, 10}), WithinAbs(0.0, kTolerance));
  CHECK_THAT(distance(round, {0, 0, 20}), WithinAbs(0.0, kTolerance));
  CHECK_THAT(distance(round, {0, 0, 10}), WithinAbs(-10.0, kTolerance));
  // The sharp corner is gone.
  CHECK_THAT(distance(sharp, {10, 10, 20}), WithinAbs(0.0, kTolerance));
  CHECK(distance(round, {10, 10, 20}) > 1.0);

  const std::string can = "export cylinder(radius: 10mm, height: 20mm, round: 3mm)";
  CHECK_THAT(distance(can, {10, 0, 10}), WithinAbs(0.0, kTolerance));
  CHECK_THAT(distance(can, {0, 0, 20}), WithinAbs(0.0, kTolerance));
  CHECK(distance(can, {10, 0, 20}) > 0.5);  // the rim is rounded off
}

TEST_CASE("offset grows or shrinks a shape") {
  CHECK_THAT(distance("export sphere(radius: 10mm).offset(by: 2mm)", {12, 0, 0}),
             WithinAbs(0.0, kTolerance));
  CHECK_THAT(distance("export sphere(radius: 10mm).offset(by: -3mm)", {7, 0, 0}),
             WithinAbs(0.0, kTolerance));
}

TEST_CASE("shell hollows a shape") {
  const Program program = valid("export sphere(radius: 10mm).shell(thickness: 2mm)");
  CHECK(distance(program, {10, 0, 0}) < 0);   // in the skin
  CHECK(distance(program, {0, 0, 0}) > 0);    // hollow inside
  CHECK_THAT(distance(program, {11, 0, 0}), WithinAbs(0.0, kTolerance));
  CHECK_THAT(distance(program, {9, 0, 0}), WithinAbs(0.0, kTolerance));
}

TEST_CASE("mirror copies the positive side onto the negative side") {
  const std::string ball = "let ball = sphere(radius: 2mm)";
  CHECK_THAT(distance(ball + ".move(x: 10mm)\nexport ball.mirror_x()", {-10, 0, 0}),
             WithinAbs(-2.0, kTolerance));
  CHECK_THAT(distance(ball + ".move(y: 10mm)\nexport ball.mirror_y()", {0, -10, 0}),
             WithinAbs(-2.0, kTolerance));
  CHECK_THAT(distance(ball + ".move(z: 10mm)\nexport ball.mirror_z()", {0, 0, -10}),
             WithinAbs(-2.0, kTolerance));
  // The original side is unchanged.
  CHECK_THAT(distance(ball + ".move(x: 10mm)\nexport ball.mirror_x()", {10, 0, 0}),
             WithinAbs(-2.0, kTolerance));
}

// --- Outlines -------------------------------------------------------------------

TEST_CASE("an extruded circle is a cylinder") {
  const Program program = valid("export circle(radius: 5mm).extrude(height: 10mm)");
  CHECK_THAT(distance(program, {0, 0, 5}), WithinAbs(-5.0, kTolerance));
  CHECK_THAT(distance(program, {6, 0, 5}), WithinAbs(1.0, kTolerance));
  CHECK_THAT(distance(program, {0, 0, 11}), WithinAbs(1.0, kTolerance));
  CHECK_THAT(distance(program, {8, 0, 14}), WithinAbs(5.0, kTolerance));  // off the rim: 3-4-5
}

TEST_CASE("an extruded rectangle is a box") {
  const Program program = valid("export rect(x: 40mm, y: 30mm).extrude(height: 10mm)");
  CHECK_THAT(distance(program, {0, 0, 5}), WithinAbs(-5.0, kTolerance));
  CHECK_THAT(distance(program, {21, 0, 5}), WithinAbs(1.0, kTolerance));
  CHECK_THAT(distance(program, {0, -17, 5}), WithinAbs(2.0, kTolerance));
}

TEST_CASE("a polygon has flat edges and reaches its radius at the corners") {
  // A hexagon with corners 10mm out: its flat edges are 10 * cos(30deg) from the centre.
  const Program program = valid("export polygon(sides: 6, radius: 10mm).extrude(height: 10mm)");
  const double to_edge = 10.0 * std::cos(std::numbers::pi / 6.0);
  CHECK_THAT(distance(program, {10, 0, 5}), WithinAbs(0.0, kTolerance));  // a corner, on +x
  CHECK_THAT(distance(program, {0, to_edge, 5}), WithinAbs(0.0, kTolerance));  // middle of an edge
  CHECK(distance(program, {0, 9.5, 5}) > 0);  // a circle of the same radius would cover this
  CHECK_THAT(distance(program, {0, 0, 5}), WithinAbs(-5.0, kTolerance));
}

TEST_CASE("outlines combine and transform like solids") {
  const std::string plate = "let plate = rect(x: 40mm, y: 20mm)\n";
  const std::string hole = "let hole = circle(radius: 4mm).move(x: 10mm)\n";

  const Program drilled = valid(plate + hole + "export (plate - hole).extrude(height: 5mm)");
  CHECK(distance(drilled, {10, 0, 2}) > 0);   // in the hole
  CHECK(distance(drilled, {-10, 0, 2}) < 0);  // solid plate

  const Program joined = valid(plate + hole + "export (plate + hole.move(x: 12mm)).extrude(height: 5mm)");
  CHECK(distance(joined, {24, 0, 2}) < 0);  // the circle now sticks out past the plate's end

  const Program turned = valid("export rect(x: 40mm, y: 2mm).rotate(by: 90deg).extrude(height: 5mm)");
  CHECK(distance(turned, {0, 15, 2}) < 0);
  CHECK(distance(turned, {15, 0, 2}) > 0);

  const Program grown = valid("export circle(radius: 5mm).offset(by: 2mm).extrude(height: 5mm)");
  CHECK_THAT(distance(grown, {7, 0, 2}), WithinAbs(0.0, kTolerance));
}

TEST_CASE("revolving an outline spins it around the z axis") {
  // A 4mm circle held 20mm from the axis sweeps out a torus.
  const Program ring = valid("export circle(radius: 4mm).move(x: 20mm).revolve()");
  const Program torus = valid("export torus(ring: 20mm, tube: 4mm)");
  for (const Point point : {Point{20, 0, 0}, Point{0, 23, 1}, Point{-14, 14, -2}, Point{0, 0, 9}}) {
    CHECK_THAT(distance(ring, point), WithinAbs(distance(torus, point), kTolerance));
  }
}

// --- Math -----------------------------------------------------------------------

TEST_CASE("math functions follow units") {
  CHECK_THAT(distance("export sphere(radius: 10mm * sin(90deg))", {0, 0, 0}),
             WithinAbs(-10.0, kTolerance));
  CHECK_THAT(distance("export sphere(radius: 10mm * cos(60deg))", {0, 0, 0}),
             WithinAbs(-5.0, kTolerance));
  CHECK_THAT(distance("export sphere(radius: sqrt(9mm * 16mm))", {0, 0, 0}),
             WithinAbs(-12.0, kTolerance));
  CHECK_THAT(distance("export sphere(radius: abs(-7mm))", {0, 0, 0}), WithinAbs(-7.0, kTolerance));
  CHECK_THAT(distance("export sphere(radius: min(3mm, 1cm))", {0, 0, 0}),
             WithinAbs(-3.0, kTolerance));
  CHECK_THAT(distance("export sphere(radius: max(3mm, 1cm))", {0, 0, 0}),
             WithinAbs(-10.0, kTolerance));
}

TEST_CASE("mistakes with the new features are reported") {
  CHECK(error("export circle(radius: 5mm)") == "'export' needs a Shape, found Profile");
  CHECK(error("export circle(radius: 5mm) + sphere(radius: 5mm)") ==
        "cannot add Profile and Shape");
  CHECK(error("export circle(radius: 5mm).shell(thickness: 1mm)") ==
        "a Profile has no method 'shell'");
  CHECK(error("export sphere(radius: 5mm).extrude(height: 1mm)") ==
        "a Shape has no method 'extrude'");
  CHECK(error("export polygon(sides: 2, radius: 5mm).extrude(height: 1mm)") ==
        "a polygon needs a whole number of sides, from 3 to 360");
  CHECK(error("export polygon(sides: 4.5, radius: 5mm).extrude(height: 1mm)") ==
        "a polygon needs a whole number of sides, from 3 to 360");
  CHECK(error("export sphere(radius: sin(5mm) * 1mm)") ==
        "expected Angle for 'an angle', found Length");
  CHECK(error("export sphere(radius: sqrt(4mm))") == "cannot take the square root of Length");
  CHECK(error("export sphere(radius: min(1mm, 2deg))") == "cannot compare Length and Angle");
  CHECK(error("export sphere(radius: 5mm).mirror_x(x: 1mm)") == "'mirror_x' has no argument 'x'");
}

TEST_CASE("a user function may reuse a built-in name") {
  CHECK_THAT(distance("fn sphere(size: Length) -> Shape { box(x: size, y: size, z: size) }\n"
                      "export sphere(size: 10mm)",
                      {5, 5, 10}),
             WithinAbs(0.0, kTolerance));
}
