#include <catch2/catch_test_macros.hpp>

#include "diagnostic.hpp"

using caliper::Diagnostic;
using caliper::line_column;
using caliper::LineColumn;
using caliper::render;
using caliper::Span;
using caliper::to_json;

TEST_CASE("offsets map to 1-based lines and columns") {
  const std::string_view source = "ab\ncd";
  CHECK(line_column(source, 0) == LineColumn{1, 1});
  CHECK(line_column(source, 2) == LineColumn{1, 3});
  CHECK(line_column(source, 3) == LineColumn{2, 1});
  CHECK(line_column(source, 5) == LineColumn{2, 3});
}

TEST_CASE("no diagnostics serialises to an empty list") {
  CHECK(to_json({}, "") == R"({"diagnostics":[]})");
}

TEST_CASE("a diagnostic serialises with resolved positions") {
  const std::string_view source = "let a = 1\nlet b = 5furlongs";
  const std::vector<Diagnostic> diagnostics{
      {"E0002", "unknown unit 'furlongs'", Span{19, 27}, "known units are mm"}};

  CHECK(to_json(diagnostics, source) ==
        R"({"diagnostics":[{"code":"E0002","message":"unknown unit 'furlongs'",)"
        R"("help":"known units are mm",)"
        R"("start":{"offset":19,"line":2,"column":10},)"
        R"("end":{"offset":27,"line":2,"column":18}}]})");
}

TEST_CASE("strings are escaped") {
  const std::vector<Diagnostic> diagnostics{{"E0001", "quote \" slash \\ newline \n", Span{}, ""}};
  CHECK(to_json(diagnostics, "") ==
        R"({"diagnostics":[{"code":"E0001","message":"quote \" slash \\ newline \n","help":"",)"
        R"("start":{"offset":0,"line":1,"column":1},"end":{"offset":0,"line":1,"column":1}}]})");
}

TEST_CASE("a diagnostic renders with its source line underlined") {
  const std::string_view source = "let a = 1\nlet b = 5furlongs\nlet c = 3";
  const Diagnostic diagnostic{"E0002", "unknown unit 'furlongs'", Span{19, 27},
                              "known units are mm"};
  CHECK(render(diagnostic, source, "cup.cal") ==
        "error[E0002]: unknown unit 'furlongs'\n"
        " --> cup.cal:2:10\n"
        "  |\n"
        "2 | let b = 5furlongs\n"
        "  |          ^^^^^^^^\n"
        "  = help: known units are mm\n");
}

TEST_CASE("a diagnostic at the end of a line points just past it") {
  const std::string_view source = "let a =\nlet b = 2";
  const Diagnostic diagnostic{"E0101", "expected an expression", Span{7, 8}, ""};
  CHECK(render(diagnostic, source, "f.cal") ==
        "error[E0101]: expected an expression\n"
        " --> f.cal:1:8\n"
        "  |\n"
        "1 | let a =\n"
        "  |        ^\n");
}

TEST_CASE("a multi-line span is underlined on its first line only") {
  const std::string_view source = "ab\ncd";
  CHECK(render(Diagnostic{"E0001", "m", Span{1, 5}, ""}, source, "f.cal") ==
        "error[E0001]: m\n --> f.cal:1:2\n  |\n1 | ab\n  |  ^\n");
}

TEST_CASE("a diagnostic at the end of the file renders") {
  const std::string_view source = "let a = (1";
  CHECK(render(Diagnostic{"E0100", "m", Span{10, 10}, ""}, source, "f.cal") ==
        "error[E0100]: m\n --> f.cal:1:11\n  |\n1 | let a = (1\n  |           ^\n");
}
