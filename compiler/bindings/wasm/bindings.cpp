#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <string>
#include <vector>

#include "compile.hpp"
#include "version.hpp"
#include "wgsl.hpp"

namespace {

using emscripten::val;

std::string version() { return std::string{caliper::version()}; }

// The quantity a parameter measures, so the playground can label its slider.
std::string kind_of(caliper::Dimension dimension) {
  if (dimension == caliper::kLength) return "length";
  if (dimension == caliper::kAngle) return "angle";
  return "number";
}

// Compiles a program. `parameter_values` is an array of numbers overriding parameter
// defaults in declaration order; pass an empty array to use the defaults.
//
// Returns { diagnostics, parameters, shader }. `shader` is null if there are errors.
val compile(const std::string& source, const val& parameter_values) {
  const std::vector<double> values = emscripten::vecFromJSArray<double>(parameter_values);
  const caliper::Program program = caliper::compile(source, values);

  val parameters = val::array();
  for (const caliper::Parameter& parameter : program.parameters) {
    val entry = val::object();
    entry.set("name", parameter.name);
    entry.set("kind", kind_of(parameter.dimension));
    entry.set("defaultValue", parameter.default_value);
    entry.set("low", parameter.low);
    entry.set("high", parameter.high);
    entry.set("structural", parameter.structural);
    parameters.call<void>("push", entry);
  }

  val result = val::object();
  result.set("diagnostics", val::global("JSON").call<val>(
                                "parse", caliper::to_json(program.diagnostics, source))["diagnostics"]);
  result.set("parameters", parameters);
  result.set("shader",
             program.root ? val{caliper::emit_wgsl(program.graph, *program.root)} : val::null());
  return result;
}

}  // namespace

EMSCRIPTEN_BINDINGS(caliper) {
  emscripten::function("version", &version);
  emscripten::function("compile", &compile);
}
