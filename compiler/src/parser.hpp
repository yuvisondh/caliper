#pragma once

#include <string_view>
#include <vector>

#include "ast.hpp"
#include "diagnostic.hpp"

namespace caliper {

struct ParseResult {
  Ast ast;
  std::vector<Diagnostic> diagnostics;  // from both the lexer and the parser
};

// Parses a whole program. Never fails: a statement that cannot be parsed is reported
// and skipped, so one mistake does not hide the rest.
//
// Binary operators, loosest to tightest:
//   ||   &&   == !=   < <= > >=   + -   * / &
ParseResult parse(std::string_view source);

}  // namespace caliper
