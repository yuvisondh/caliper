#include "diagnostic.hpp"

#include <cstdint>
#include <cstdio>

namespace caliper {
namespace {

void append_string(std::string& out, std::string_view value) {
  out += '"';
  for (const char c : value) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          char escaped[7];
          std::snprintf(escaped, sizeof escaped, "\\u%04x", static_cast<unsigned>(c));
          out += escaped;
        } else {
          out += c;
        }
    }
  }
  out += '"';
}

void append_position(std::string& out, std::string_view source, std::uint32_t offset) {
  const LineColumn position = line_column(source, offset);
  out += "{\"offset\":" + std::to_string(offset);
  out += ",\"line\":" + std::to_string(position.line);
  out += ",\"column\":" + std::to_string(position.column) + "}";
}

}  // namespace

std::string to_json(const std::vector<Diagnostic>& diagnostics, std::string_view source) {
  std::string out = "{\"diagnostics\":[";
  bool first = true;
  for (const Diagnostic& diagnostic : diagnostics) {
    if (!first) out += ',';
    first = false;

    out += "{\"code\":";
    append_string(out, diagnostic.code);
    out += ",\"message\":";
    append_string(out, diagnostic.message);
    out += ",\"help\":";
    append_string(out, diagnostic.help);
    out += ",\"start\":";
    append_position(out, source, diagnostic.span.begin);
    out += ",\"end\":";
    append_position(out, source, diagnostic.span.end);
    out += '}';
  }
  out += "]}";
  return out;
}

}  // namespace caliper
