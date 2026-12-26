#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "compile.hpp"
#include "mesh.hpp"
#include "tape.hpp"

using caliper::Box;
using caliper::Interval;
using caliper::Mesh;
using caliper::Point;
using caliper::Program;
using caliper::Tape;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

Program compiled(const std::string& source) {
  Program program = caliper::compile(source);
  REQUIRE(program.diagnostics.empty());
  REQUIRE(program.root.has_value());
  return program;
}

std::vector<double> defaults(const Program& program) {
  std::vector<double> values;
  for (const auto& parameter : program.parameters) values.push_back(parameter.default_value);
  return values;
}

Mesh meshed(const Program& program, double cell) {
  return caliper::triangulate(program.graph, *program.root, defaults(program), cell);
}

// In a closed surface every edge is walked once in each direction for every pair of
// triangles that meet there. A hole or a flipped triangle breaks the balance.
bool is_closed(const Mesh& mesh) {
  std::map<std::pair<std::uint32_t, std::uint32_t>, int> balance;
  for (const auto& [a, b, c] : mesh.triangles) {
    for (const auto& [from, to] : {std::pair{a, b}, std::pair{b, c}, std::pair{c, a}}) {
      balance[std::minmax(from, to)] += from < to ? 1 : -1;
    }
  }
  return std::ranges::all_of(balance, [](const auto& entry) { return entry.second == 0; });
}

// Positive when the triangles face outwards.
double volume(const Mesh& mesh) {
  double total = 0.0;
  for (const auto& [i, j, k] : mesh.triangles) {
    const Point a = mesh.vertices[i], b = mesh.vertices[j], c = mesh.vertices[k];
    total += a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) +
             a.z * (b.x * c.y - b.y * c.x);
  }
  return total / 6.0;
}

}  // namespace

TEST_CASE("a meshed sphere has the volume of a sphere") {
  const Mesh mesh = meshed(compiled("export sphere(radius: 10mm)"), 0.5);
  CHECK(is_closed(mesh));
  CHECK_THAT(volume(mesh), WithinRel(4.0 / 3.0 * std::numbers::pi * 1000.0, 0.005));
}

TEST_CASE("mesh vertices lie on the surface") {
  const Program program = compiled("export torus(ring: 20mm, tube: 6mm)");
  for (const Point& vertex : meshed(program, 1.0).vertices) {
    REQUIRE_THAT(caliper::evaluate(program.graph, *program.root, vertex), WithinAbs(0.0, 0.05));
  }
}

TEST_CASE("a meshed box keeps its sharp corners") {
  const Mesh mesh = meshed(compiled("export box(x: 10mm, y: 20mm, z: 30mm)"), 0.7);
  CHECK(is_closed(mesh));
  CHECK_THAT(volume(mesh), WithinRel(6000.0, 0.001));

  const Point corner{5.0, 10.0, 30.0};
  const bool has_corner = std::ranges::any_of(mesh.vertices, [&](const Point& p) {
    return std::hypot(p.x - corner.x, p.y - corner.y, p.z - corner.z) < 0.02;
  });
  CHECK(has_corner);
}

TEST_CASE("a hole through a part is meshed as part of its surface") {
  const Mesh mesh = meshed(
      compiled("export cylinder(radius: 10mm, height: 5mm) - cylinder(radius: 4mm, height: 5mm)"),
      0.4);
  CHECK(is_closed(mesh));
  CHECK_THAT(volume(mesh), WithinRel(std::numbers::pi * (100.0 - 16.0) * 5.0, 0.01));
}

TEST_CASE("meshing uses the parameter values it is given") {
  const Program program = compiled("param r = 5mm in 1mm..20mm\nexport sphere(radius: r)");
  const std::vector<double> bigger{10.0};
  const Mesh mesh = caliper::triangulate(program.graph, *program.root, bigger, 0.5);
  CHECK_THAT(volume(mesh), WithinRel(4.0 / 3.0 * std::numbers::pi * 1000.0, 0.005));
}

TEST_CASE("every example meshes to a closed solid") {
  const std::string name = GENERATE("bracket", "cup", "gear", "rounded_block", "vase");
  CAPTURE(name);
  std::ifstream file{std::string{CALIPER_EXAMPLES_DIR} + "/" + name + ".cal"};
  const std::string source{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
  const Program program = compiled(source);
  const auto bounds = caliper::find_bounds(program.graph, *program.root, defaults(program));
  REQUIRE(bounds.has_value());

  // Coarser than a real export, to keep the test quick.
  const Mesh mesh = meshed(program, caliper::default_cell(*bounds) * 4.0);
  CHECK(mesh.triangles.size() > 1000);
  CHECK(is_closed(mesh));
  CHECK(volume(mesh) > 0.0);
}

TEST_CASE("bounds contain a part that is far from the origin") {
  const Program program = compiled("export sphere(radius: 2mm).move(x: 900mm, y: -50mm)");
  const auto bounds = caliper::find_bounds(program.graph, *program.root, {});
  REQUIRE(bounds.has_value());
  CHECK(bounds->low.x <= 898.0);
  CHECK(bounds->high.x >= 902.0);
  CHECK(bounds->high.x - bounds->low.x < 6.0);
}

TEST_CASE("an empty shape has no bounds and no triangles") {
  const Program program =
      compiled("export sphere(radius: 5mm) & sphere(radius: 5mm).move(x: 100mm)");
  CHECK_FALSE(caliper::find_bounds(program.graph, *program.root, {}).has_value());
  CHECK(meshed(program, 1.0).triangles.empty());
}

TEST_CASE("a tape agrees with the reference interpreter") {
  const Program program = compiled(
      "param r = 3mm in 1mm..5mm\n"
      "export box(x: 20mm, y: 10mm, z: 8mm, round: 1mm).rotate(z: 30deg)"
      ".blend(sphere(radius: r).move(z: 8mm), radius: 2mm)");
  const std::vector<double> values{4.0};
  Tape tape{program.graph, *program.root, values};
  for (const Point& p : {Point{0, 0, 0}, Point{5, -3, 9}, Point{-12, 7, 2}, Point{0.1, 0.2, 13}}) {
    CHECK(tape.at(p) == caliper::evaluate(program.graph, *program.root, p, values));
  }
}

TEST_CASE("an interval contains every value found inside its box") {
  const Program program = compiled(
      "export (torus(ring: 12mm, tube: 4mm).rotate(x: 40deg)"
      ".blend(cone(radius: 9mm, top: 2mm, height: 15mm), radius: 3mm)).shell(thickness: 1mm)");
  Tape tape{program.graph, *program.root, {}};
  const Point low = GENERATE(Point{-20, -20, -20}, Point{-3, 2, 1}, Point{5, -9, 7}, Point{0, 0, 0});
  const double size = GENERATE(0.5, 4.0, 30.0);
  const Interval range = tape.over(low, {low.x + size, low.y + size, low.z + size});
  for (int i = 0; i < 6 * 6 * 6; ++i) {
    const Point p{low.x + size * (i % 6) / 5, low.y + size * (i / 6 % 6) / 5,
                  low.z + size * (i / 36) / 5};
    const double value = tape.at(p);
    REQUIRE(value >= range.low - 1e-9);
    REQUIRE(value <= range.high + 1e-9);
  }
}

TEST_CASE("a simplified tape gives the same values inside its box") {
  const Program program = compiled(
      "let tooth = box(x: 7mm, y: 4mm, z: 8mm, round: 1mm).move(x: 30mm)\n"
      "export cylinder(radius: 30mm, height: 8mm)"
      ".blend(union(for i in 0..16 => tooth.rotate(z: i * 22.5deg)), radius: 1mm)"
      " - cylinder(radius: 5mm, height: 10mm).move(z: -1mm)");
  Tape tape{program.graph, *program.root, {}};
  const Point low = GENERATE(Point{28, -3, 5}, Point{3, 1, 6}, Point{-24, 17, -1}, Point{0, 0, 0});
  tape.over(low, {low.x + 5, low.y + 5, low.z + 5});
  Tape shorter = tape.simplified();
  for (int i = 0; i < 6 * 6 * 6; ++i) {
    const Point p{low.x + i % 6, low.y + i / 6 % 6, low.z + i / 36};
    REQUIRE(shorter.at(p) == tape.at(p));
  }
}

TEST_CASE("an STL file has a header, a count and fifty bytes per triangle") {
  const Mesh mesh = meshed(compiled("export box(x: 4mm, y: 4mm, z: 4mm)"), 1.0);
  const std::string stl = caliper::to_stl(mesh);
  REQUIRE(stl.size() == 84 + 50 * mesh.triangles.size());
  CHECK_FALSE(stl.starts_with("solid"));  // that word marks the text version of the format

  std::uint32_t count = 0;
  for (int i = 0; i < 4; ++i) {
    count |= static_cast<std::uint32_t>(static_cast<unsigned char>(stl[80 + i])) << (8 * i);
  }
  CHECK(count == mesh.triangles.size());
}
