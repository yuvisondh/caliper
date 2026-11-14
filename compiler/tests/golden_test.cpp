// Golden tests: each `<name>.cal` under tests/golden has a `<name>.expected` holding
// the diagnostics it should produce followed by its syntax tree.
//
// To regenerate the expected files after an intended change:
//   CALIPER_UPDATE_GOLDEN=1 ctest --preset native-debug

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "compile.hpp"
#include "diagnostic.hpp"
#include "parser.hpp"

namespace fs = std::filesystem;

namespace {

std::string read(const fs::path& path) {
  std::ifstream file{path, std::ios::binary};
  return std::string{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

std::vector<fs::path> programs_in(const fs::path& directory) {
  std::vector<fs::path> programs;
  for (const fs::directory_entry& entry : fs::directory_iterator{directory}) {
    if (entry.path().extension() == ".cal") programs.push_back(entry.path());
  }
  std::sort(programs.begin(), programs.end());
  return programs;
}

std::string actual_output(const fs::path& program) {
  const std::string source = read(program);
  const caliper::ParseResult result = caliper::parse(source);

  std::string out;
  for (const caliper::Diagnostic& diagnostic : result.diagnostics) {
    out += caliper::render(diagnostic, source, program.filename().string()) + "\n";
  }
  out += caliper::dump(result.ast, source);
  return out;
}

}  // namespace

TEST_CASE("golden programs produce their expected output") {
  const bool update = std::getenv("CALIPER_UPDATE_GOLDEN") != nullptr;
  const std::vector<fs::path> programs = programs_in(CALIPER_GOLDEN_DIR);
  REQUIRE_FALSE(programs.empty());

  for (const fs::path& program : programs) {
    fs::path expected = program;
    expected.replace_extension(".expected");
    const std::string actual = actual_output(program);

    if (update) {
      std::ofstream{expected, std::ios::binary} << actual;
      continue;
    }
    INFO(program.filename().string());
    CHECK(actual == read(expected));
  }
}

TEST_CASE("example programs have no errors") {
  const std::vector<fs::path> programs = programs_in(CALIPER_EXAMPLES_DIR);
  REQUIRE_FALSE(programs.empty());

  for (const fs::path& program : programs) {
    INFO(program.filename().string());
    const caliper::Program compiled = caliper::compile(read(program));
    for (const caliper::Diagnostic& diagnostic : compiled.diagnostics) {
      UNSCOPED_INFO(diagnostic.message);
    }
    CHECK(compiled.diagnostics.empty());
    CHECK(compiled.root.has_value());
  }
}
