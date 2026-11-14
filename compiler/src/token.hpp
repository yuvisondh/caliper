#pragma once

#include <cstdint>
#include <string_view>

#include "source.hpp"

namespace caliper {

enum class TokenKind : std::uint8_t {
  Number,
  Identifier,

  // Keywords
  KwLet,
  KwParam,
  KwFn,
  KwExport,
  KwIf,
  KwElse,
  KwFor,
  KwIn,
  KwTrue,
  KwFalse,

  // Punctuation
  LParen,
  RParen,
  LBrace,
  RBrace,
  Comma,
  Colon,
  Dot,
  DotDot,
  Arrow,     // ->
  FatArrow,  // =>

  // Operators
  Plus,
  Minus,
  Star,
  Slash,
  Amp,
  AmpAmp,
  PipePipe,
  Bang,
  Equal,
  EqualEqual,
  BangEqual,
  Less,
  LessEqual,
  Greater,
  GreaterEqual,

  Newline,
  EndOfFile,
};

// The unit suffix written on a number literal, e.g. the `mm` in `20mm`.
enum class Unit : std::uint8_t { None, Millimetre, Centimetre, Metre, Inch, Degree, Radian };

struct Token {
  TokenKind kind;
  Span span;
  double value = 0.0;      // Number only
  Unit unit = Unit::None;  // Number only
};

// How a token is named in an error message, e.g. "')'" or "a number".
std::string_view describe(TokenKind kind);

// The source spelling of a unit, e.g. "mm". Empty for Unit::None.
std::string_view suffix(Unit unit);

}  // namespace caliper
