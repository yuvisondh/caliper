#pragma once

#include <cstdint>
#include <string_view>

namespace caliper {

// A half-open byte range [begin, end) into the source text.
struct Span {
  std::uint32_t begin = 0;
  std::uint32_t end = 0;

  friend bool operator==(const Span&, const Span&) = default;
};

// A 1-based position. Columns count bytes, not characters.
struct LineColumn {
  std::uint32_t line = 1;
  std::uint32_t column = 1;

  friend bool operator==(const LineColumn&, const LineColumn&) = default;
};

LineColumn line_column(std::string_view source, std::uint32_t offset);

inline std::string_view text(std::string_view source, Span span) {
  return source.substr(span.begin, span.end - span.begin);
}

}  // namespace caliper
