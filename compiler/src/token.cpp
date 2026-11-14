#include "token.hpp"

namespace caliper {

std::string_view describe(TokenKind kind) {
  switch (kind) {
    case TokenKind::Number:
      return "a number";
    case TokenKind::Identifier:
      return "a name";
    case TokenKind::KwLet:
      return "'let'";
    case TokenKind::KwParam:
      return "'param'";
    case TokenKind::KwFn:
      return "'fn'";
    case TokenKind::KwExport:
      return "'export'";
    case TokenKind::KwIf:
      return "'if'";
    case TokenKind::KwElse:
      return "'else'";
    case TokenKind::KwFor:
      return "'for'";
    case TokenKind::KwIn:
      return "'in'";
    case TokenKind::KwTrue:
      return "'true'";
    case TokenKind::KwFalse:
      return "'false'";
    case TokenKind::LParen:
      return "'('";
    case TokenKind::RParen:
      return "')'";
    case TokenKind::LBrace:
      return "'{'";
    case TokenKind::RBrace:
      return "'}'";
    case TokenKind::Comma:
      return "','";
    case TokenKind::Colon:
      return "':'";
    case TokenKind::Dot:
      return "'.'";
    case TokenKind::DotDot:
      return "'..'";
    case TokenKind::Arrow:
      return "'->'";
    case TokenKind::FatArrow:
      return "'=>'";
    case TokenKind::Plus:
      return "'+'";
    case TokenKind::Minus:
      return "'-'";
    case TokenKind::Star:
      return "'*'";
    case TokenKind::Slash:
      return "'/'";
    case TokenKind::Amp:
      return "'&'";
    case TokenKind::AmpAmp:
      return "'&&'";
    case TokenKind::PipePipe:
      return "'||'";
    case TokenKind::Bang:
      return "'!'";
    case TokenKind::Equal:
      return "'='";
    case TokenKind::EqualEqual:
      return "'=='";
    case TokenKind::BangEqual:
      return "'!='";
    case TokenKind::Less:
      return "'<'";
    case TokenKind::LessEqual:
      return "'<='";
    case TokenKind::Greater:
      return "'>'";
    case TokenKind::GreaterEqual:
      return "'>='";
    case TokenKind::Newline:
      return "the end of the line";
    case TokenKind::EndOfFile:
      return "the end of the file";
  }
  return "an unknown token";
}

std::string_view suffix(Unit unit) {
  switch (unit) {
    case Unit::None:
      return "";
    case Unit::Millimetre:
      return "mm";
    case Unit::Centimetre:
      return "cm";
    case Unit::Metre:
      return "m";
    case Unit::Inch:
      return "in";
    case Unit::Degree:
      return "deg";
    case Unit::Radian:
      return "rad";
  }
  return "";
}

}  // namespace caliper
