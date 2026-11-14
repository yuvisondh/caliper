#include "lexer.hpp"

#include <array>
#include <charconv>
#include <string>
#include <utility>

namespace caliper {
namespace {

bool is_digit(char c) { return c >= '0' && c <= '9'; }

bool is_identifier_start(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool is_identifier_part(char c) { return is_identifier_start(c) || is_digit(c); }

bool is_utf8_continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

struct Keyword {
  std::string_view text;
  TokenKind kind;
};

constexpr std::array<Keyword, 10> kKeywords{{
    {"let", TokenKind::KwLet},
    {"param", TokenKind::KwParam},
    {"fn", TokenKind::KwFn},
    {"export", TokenKind::KwExport},
    {"if", TokenKind::KwIf},
    {"else", TokenKind::KwElse},
    {"for", TokenKind::KwFor},
    {"in", TokenKind::KwIn},
    {"true", TokenKind::KwTrue},
    {"false", TokenKind::KwFalse},
}};

struct UnitSuffix {
  std::string_view text;
  Unit unit;
};

constexpr std::array<UnitSuffix, 6> kUnits{{
    {"mm", Unit::Millimetre},
    {"cm", Unit::Centimetre},
    {"m", Unit::Metre},
    {"in", Unit::Inch},
    {"deg", Unit::Degree},
    {"rad", Unit::Radian},
}};

class Lexer {
 public:
  explicit Lexer(std::string_view source) : source_(source) {}

  LexResult run() {
    while (!at_end()) scan_token();
    push(TokenKind::EndOfFile, position_);
    return std::move(result_);
  }

 private:
  bool at_end() const { return position_ >= source_.size(); }
  char peek() const { return at_end() ? '\0' : source_[position_]; }
  char peek_next() const {
    return position_ + 1 < source_.size() ? source_[position_ + 1] : '\0';
  }
  char advance() { return source_[position_++]; }

  bool match(char expected) {
    if (peek() != expected) return false;
    ++position_;
    return true;
  }

  Token& push(TokenKind kind, std::uint32_t start) {
    return result_.tokens.emplace_back(Token{kind, Span{start, position_}});
  }

  void report(std::string code, std::string message, std::uint32_t start, std::string help = {}) {
    result_.diagnostics.push_back(Diagnostic{
        std::move(code), std::move(message), Span{start, position_}, std::move(help)});
  }

  void scan_token() {
    const std::uint32_t start = position_;
    const char c = advance();
    switch (c) {
      case ' ':
      case '\t':
      case '\r':
        return;
      case '\n':
        if (paren_depth_ == 0) push(TokenKind::Newline, start);
        return;
      case '(':
        ++paren_depth_;
        push(TokenKind::LParen, start);
        return;
      case ')':
        if (paren_depth_ > 0) --paren_depth_;
        push(TokenKind::RParen, start);
        return;
      case '{':
        // A block starts a fresh statement context, even inside parentheses.
        enclosing_paren_depths_.push_back(std::exchange(paren_depth_, 0));
        push(TokenKind::LBrace, start);
        return;
      case '}':
        if (!enclosing_paren_depths_.empty()) {
          paren_depth_ = enclosing_paren_depths_.back();
          enclosing_paren_depths_.pop_back();
        }
        push(TokenKind::RBrace, start);
        return;
      case ',':
        push(TokenKind::Comma, start);
        return;
      case ':':
        push(TokenKind::Colon, start);
        return;
      case '+':
        push(TokenKind::Plus, start);
        return;
      case '*':
        push(TokenKind::Star, start);
        return;
      case '.':
        push(match('.') ? TokenKind::DotDot : TokenKind::Dot, start);
        return;
      case '-':
        push(match('>') ? TokenKind::Arrow : TokenKind::Minus, start);
        return;
      case '/':
        if (match('/')) {
          while (!at_end() && peek() != '\n') ++position_;
          return;
        }
        push(TokenKind::Slash, start);
        return;
      case '&':
        push(match('&') ? TokenKind::AmpAmp : TokenKind::Amp, start);
        return;
      case '|':
        if (match('|')) {
          push(TokenKind::PipePipe, start);
        } else {
          report("E0001", "unexpected character '|'", start, "use '||' for logical or");
        }
        return;
      case '!':
        push(match('=') ? TokenKind::BangEqual : TokenKind::Bang, start);
        return;
      case '=':
        if (match('=')) {
          push(TokenKind::EqualEqual, start);
        } else if (match('>')) {
          push(TokenKind::FatArrow, start);
        } else {
          push(TokenKind::Equal, start);
        }
        return;
      case '<':
        push(match('=') ? TokenKind::LessEqual : TokenKind::Less, start);
        return;
      case '>':
        push(match('=') ? TokenKind::GreaterEqual : TokenKind::Greater, start);
        return;
      default:
        break;
    }

    if (is_digit(c)) {
      number(start);
    } else if (is_identifier_start(c)) {
      identifier(start);
    } else {
      // Consume the rest of a multi-byte character so it is reported once.
      while (is_utf8_continuation(peek())) ++position_;
      report("E0001",
             "unexpected character '" + std::string{source_.substr(start, position_ - start)} + "'",
             start);
    }
  }

  void number(std::uint32_t start) {
    while (is_digit(peek())) ++position_;
    // `0..n` is a range, so only take the dot when a digit follows it.
    if (peek() == '.' && is_digit(peek_next())) {
      ++position_;
      while (is_digit(peek())) ++position_;
    }
    const std::uint32_t digits_end = position_;

    Unit unit = Unit::None;
    if (is_identifier_start(peek())) {
      while (is_identifier_part(peek())) ++position_;
      const std::string_view suffix = source_.substr(digits_end, position_ - digits_end);
      bool known = false;
      for (const UnitSuffix& candidate : kUnits) {
        if (candidate.text == suffix) {
          unit = candidate.unit;
          known = true;
          break;
        }
      }
      if (!known) {
        report("E0002", "unknown unit '" + std::string{suffix} + "'", digits_end,
               "known units are mm, cm, m, in, deg and rad");
      }
    }

    double value = 0.0;
    std::from_chars(source_.data() + start, source_.data() + digits_end, value);

    Token& token = push(TokenKind::Number, start);
    token.value = value;
    token.unit = unit;
  }

  void identifier(std::uint32_t start) {
    while (is_identifier_part(peek())) ++position_;
    const std::string_view word = source_.substr(start, position_ - start);
    TokenKind kind = TokenKind::Identifier;
    for (const Keyword& keyword : kKeywords) {
      if (keyword.text == word) {
        kind = keyword.kind;
        break;
      }
    }
    push(kind, start);
  }

  std::string_view source_;
  std::uint32_t position_ = 0;
  std::uint32_t paren_depth_ = 0;
  std::vector<std::uint32_t> enclosing_paren_depths_;
  LexResult result_;
};

}  // namespace

LexResult lex(std::string_view source) { return Lexer{source}.run(); }

}  // namespace caliper
