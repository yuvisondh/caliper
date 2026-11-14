#include "diagnostic.hpp"

#include <algorithm>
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

std::string render(const Diagnostic& diagnostic, std::string_view source,
                   std::string_view filename) {
  const std::uint32_t begin = diagnostic.span.begin;
  const LineColumn position = line_column(source, begin);

  // The line containing the start of the span. A span that starts on a newline
  // belongs to the line that newline ends.
  const std::size_t previous_newline = begin == 0 ? std::string_view::npos
                                                  : source.rfind('\n', begin - 1);
  const std::size_t line_begin =
      previous_newline == std::string_view::npos ? 0 : previous_newline + 1;
  const std::size_t next_newline = source.find('\n', begin);
  const std::size_t line_end =
      next_newline == std::string_view::npos ? source.size() : next_newline;
  const std::string_view line = source.substr(line_begin, line_end - line_begin);

  const std::size_t underline_end = std::min<std::size_t>(diagnostic.span.end, line_end);
  const std::size_t underline_length = underline_end > begin ? underline_end - begin : 1;

  const std::string line_number = std::to_string(position.line);
  const std::string gutter(line_number.size(), ' ');

  std::string out = "error[" + diagnostic.code + "]: " + diagnostic.message + "\n";
  out += gutter + "--> " + std::string{filename} + ":" + line_number + ":" +
         std::to_string(position.column) + "\n";
  out += gutter + " |\n";
  out += line_number + " | " + std::string{line} + "\n";
  out += gutter + " | ";
  // Tabs are copied so the underline lines up however wide the terminal draws them.
  for (const char c : line.substr(0, begin - line_begin)) out += c == '\t' ? '\t' : ' ';
  out += std::string(underline_length, '^') + "\n";
  if (!diagnostic.help.empty()) out += gutter + " = help: " + diagnostic.help + "\n";
  return out;
}

}  // namespace caliper
