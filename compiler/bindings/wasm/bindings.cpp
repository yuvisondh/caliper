#include <emscripten/bind.h>

#include <string>

#include "version.hpp"

namespace {

std::string version() { return std::string{caliper::version()}; }

}  // namespace

EMSCRIPTEN_BINDINGS(caliper) { emscripten::function("version", &version); }
