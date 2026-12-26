#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "compile.hpp"
#include "diagnostic.hpp"
#include "mesh.hpp"
#include "version.hpp"

namespace {

constexpr int kExitOk = 0;
constexpr int kExitDiagnostics = 1;
constexpr int kExitUsage = 2;

constexpr std::string_view kUsage =
    "usage:\n"
    "  caliper check <file> [--json]                  report errors in a program\n"
    "  caliper export <file> <out.stl> [--cell <mm>]  write the shape as a 3D-printable mesh\n"
    "  caliper --version                              print the version\n";

std::optional<std::string> read_file(const std::string& path) {
  std::ifstream file{path, std::ios::binary};
  if (!file) return std::nullopt;
  return std::string{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

int check(const std::string& path, bool json) {
  const auto source = read_file(path);
  if (!source) {
    std::cerr << "caliper: cannot read '" << path << "'\n";
    return kExitUsage;
  }

  const caliper::Program result = caliper::compile(*source);
  if (json) {
    std::cout << caliper::to_json(result.diagnostics, *source) << '\n';
  } else {
    for (const caliper::Diagnostic& diagnostic : result.diagnostics) {
      std::cerr << caliper::render(diagnostic, *source, path) << '\n';
    }
    if (result.diagnostics.empty()) std::cout << path << ": no errors\n";
  }
  return result.diagnostics.empty() ? kExitOk : kExitDiagnostics;
}

// Writes the program's shape to an STL file. A `cell` of zero picks a size to suit it.
int export_stl(const std::string& path, const std::string& output, double cell) {
  const auto source = read_file(path);
  if (!source) {
    std::cerr << "caliper: cannot read '" << path << "'\n";
    return kExitUsage;
  }

  const caliper::Program program = caliper::compile(*source);
  if (!program.root) {
    for (const caliper::Diagnostic& diagnostic : program.diagnostics) {
      std::cerr << caliper::render(diagnostic, *source, path) << '\n';
    }
    return kExitDiagnostics;
  }

  std::vector<double> parameters;
  for (const caliper::Parameter& parameter : program.parameters) {
    parameters.push_back(parameter.default_value);
  }

  const auto bounds = caliper::find_bounds(program.graph, *program.root, parameters);
  if (!bounds) {
    std::cerr << "caliper: the shape is empty, so there is nothing to export\n";
    return kExitDiagnostics;
  }
  const double size = std::max({bounds->high.x - bounds->low.x, bounds->high.y - bounds->low.y,
                                bounds->high.z - bounds->low.z});
  if (cell == 0.0) cell = caliper::default_cell(*bounds);
  if (cell * caliper::kMaxMeshCells < size) {
    std::cerr << "caliper: --cell is too small for a shape this size; use at least "
              << size / caliper::kMaxMeshCells << "\n";
    return kExitUsage;
  }

  const caliper::Mesh mesh = caliper::triangulate(program.graph, *program.root, parameters, cell);
  std::ofstream file{output, std::ios::binary};
  file << caliper::to_stl(mesh);
  file.close();
  if (!file) {
    std::cerr << "caliper: cannot write '" << output << "'\n";
    return kExitUsage;
  }
  std::cout << output << ": " << mesh.triangles.size() << " triangles\n";
  return kExitOk;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string_view command = argc > 1 ? argv[1] : "";

  if (command == "--version" && argc == 2) {
    std::cout << "caliper " << caliper::version() << '\n';
    return kExitOk;
  }
  if (command == "check" && argc == 3) return check(argv[2], false);
  if (command == "check" && argc == 4 && std::string_view{argv[3]} == "--json") {
    return check(argv[2], true);
  }

  if (command == "export" && argc == 4) return export_stl(argv[2], argv[3], 0.0);
  if (command == "export" && argc == 6 && std::string_view{argv[4]} == "--cell") {
    char* end = nullptr;
    const double cell = std::strtod(argv[5], &end);
    if (end != argv[5] && *end == '\0' && cell > 0.0) return export_stl(argv[2], argv[3], cell);
  }

  std::cerr << kUsage;
  return kExitUsage;
}
