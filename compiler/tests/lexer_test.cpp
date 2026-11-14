#include <catch2/catch_test_macros.hpp>

#include <string_view>
#include <vector>

#include "lexer.hpp"

using caliper::lex;
using caliper::Span;
using caliper::TokenKind;
using caliper::Unit;

namespace {

std::vector<TokenKind> kinds(std::string_view source) {
  std::vector<TokenKind> result;
  for (const caliper::Token& token : lex(source).tokens) result.push_back(token.kind);
  return result;
}

}  // namespace

TEST_CASE("empty source is a single end-of-file token") {
  const auto result = lex("");
  REQUIRE(result.tokens.size() == 1);
  CHECK(result.tokens[0].kind == TokenKind::EndOfFile);
  CHECK(result.diagnostics.empty());
}

TEST_CASE("a let binding") {
  CHECK(kinds("let wall = 2mm") == std::vector{TokenKind::KwLet, TokenKind::Identifier,
                                               TokenKind::Equal, TokenKind::Number,
                                               TokenKind::EndOfFile});
}

TEST_CASE("numbers carry their value and unit") {
  const auto result = lex("3 0.5 20mm 2.5cm 1m 1in 45deg 0.5rad");
  REQUIRE(result.diagnostics.empty());
  REQUIRE(result.tokens.size() == 9);

  CHECK(result.tokens[0].value == 3.0);
  CHECK(result.tokens[0].unit == Unit::None);
  CHECK(result.tokens[1].value == 0.5);
  CHECK(result.tokens[2].value == 20.0);
  CHECK(result.tokens[2].unit == Unit::Millimetre);
  CHECK(result.tokens[3].unit == Unit::Centimetre);
  CHECK(result.tokens[4].unit == Unit::Metre);
  CHECK(result.tokens[5].unit == Unit::Inch);
  CHECK(result.tokens[6].unit == Unit::Degree);
  CHECK(result.tokens[7].unit == Unit::Radian);
}

TEST_CASE("a number's span covers its unit") {
  const auto result = lex("20mm");
  CHECK(result.tokens[0].span == Span{0, 4});
}

TEST_CASE("`in` is a unit when attached to a number and a keyword otherwise") {
  CHECK(kinds("1in in 2in") == std::vector{TokenKind::Number, TokenKind::KwIn, TokenKind::Number,
                                           TokenKind::EndOfFile});
}

TEST_CASE("a range between integers is not a decimal") {
  const auto result = lex("0..holes");
  CHECK(kinds("0..holes") == std::vector{TokenKind::Number, TokenKind::DotDot,
                                         TokenKind::Identifier, TokenKind::EndOfFile});
  CHECK(result.tokens[0].value == 0.0);
}

TEST_CASE("method calls on numbers and names") {
  CHECK(kinds("a.move") == std::vector{TokenKind::Identifier, TokenKind::Dot,
                                       TokenKind::Identifier, TokenKind::EndOfFile});
}

TEST_CASE("multi-character operators") {
  CHECK(kinds("-> => == != <= >= && || ..") ==
        std::vector{TokenKind::Arrow, TokenKind::FatArrow, TokenKind::EqualEqual,
                    TokenKind::BangEqual, TokenKind::LessEqual, TokenKind::GreaterEqual,
                    TokenKind::AmpAmp, TokenKind::PipePipe, TokenKind::DotDot,
                    TokenKind::EndOfFile});
}

TEST_CASE("comments run to the end of the line") {
  CHECK(kinds("a // note\nb") == std::vector{TokenKind::Identifier, TokenKind::Newline,
                                             TokenKind::Identifier, TokenKind::EndOfFile});
}

TEST_CASE("newlines inside parentheses are not tokens") {
  CHECK(kinds("f(\n  a,\n  b\n)\n") ==
        std::vector{TokenKind::Identifier, TokenKind::LParen, TokenKind::Identifier,
                    TokenKind::Comma, TokenKind::Identifier, TokenKind::RParen,
                    TokenKind::Newline, TokenKind::EndOfFile});
}

TEST_CASE("a block inside parentheses still separates statements") {
  CHECK(kinds("f({\na\n})") ==
        std::vector{TokenKind::Identifier, TokenKind::LParen, TokenKind::LBrace,
                    TokenKind::Newline, TokenKind::Identifier, TokenKind::Newline,
                    TokenKind::RBrace, TokenKind::RParen, TokenKind::EndOfFile});
}

TEST_CASE("an unknown unit is reported and lexing continues") {
  const auto result = lex("5furlongs + 1mm");
  REQUIRE(result.diagnostics.size() == 1);
  CHECK(result.diagnostics[0].code == "E0002");
  CHECK(result.diagnostics[0].message == "unknown unit 'furlongs'");
  CHECK(result.diagnostics[0].span == Span{1, 9});
  CHECK(result.tokens.size() == 4);
}

TEST_CASE("an unexpected character is reported and skipped") {
  const auto result = lex("a # b");
  REQUIRE(result.diagnostics.size() == 1);
  CHECK(result.diagnostics[0].code == "E0001");
  CHECK(result.diagnostics[0].message == "unexpected character '#'");
  CHECK(result.diagnostics[0].span == Span{2, 3});
  CHECK(result.tokens.size() == 3);
}

TEST_CASE("a multi-byte character is reported once") {
  const auto result = lex("a \xC3\xA9 b");  // U+00E9
  REQUIRE(result.diagnostics.size() == 1);
  CHECK(result.diagnostics[0].span == Span{2, 4});
}
