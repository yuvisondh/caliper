#pragma once

#include <string_view>
#include <vector>

#include "diagnostic.hpp"
#include "token.hpp"

namespace caliper {

struct LexResult {
  std::vector<Token> tokens;  // always ends with EndOfFile
  std::vector<Diagnostic> diagnostics;
};

// Splits source text into tokens. Never fails: unrecognised input is reported as a
// diagnostic and skipped, so later stages can still report their own errors.
//
// Newlines end statements, so they are tokens. A newline inside parentheses is not
// emitted, which lets argument lists span several lines.
LexResult lex(std::string_view source);

}  // namespace caliper
