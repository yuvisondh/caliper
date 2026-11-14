#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include "diagnostic.hpp"
#include "parser.hpp"
#include "version.hpp"

namespace {

constexpr int kExitOk = 0;
constexpr int kExitDiagnostics = 1;
constexpr int kExitUsage = 2;

constexpr std::string_view kUsage =
    "usage:\n"
    "  caliper check <file> [--json]   report errors in a program\n"
    "  caliper --version               print the version\n";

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

  const caliper::ParseResult result = caliper::parse(*source);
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

  std::cerr << kUsage;
  return kExitUsage;
}
