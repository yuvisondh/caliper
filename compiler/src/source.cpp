#include "source.hpp"

namespace caliper {

LineColumn line_column(std::string_view source, std::uint32_t offset) {
  LineColumn position;
  for (std::uint32_t i = 0; i < offset && i < source.size(); ++i) {
    if (source[i] == '\n') {
      ++position.line;
      position.column = 1;
    } else {
      ++position.column;
    }
  }
  return position;
}

}  // namespace caliper
