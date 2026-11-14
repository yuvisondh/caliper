#include "parser.hpp"

#include <optional>
#include <string>
#include <utility>

#include "lexer.hpp"

namespace caliper {
namespace {

// Deeper nesting than this is reported instead of parsed, which bounds recursion.
constexpr int kMaxDepth = 200;

struct BinaryRule {
  BinaryOp op;
  int precedence;
};

std::optional<BinaryRule> binary_rule(TokenKind kind) {
  switch (kind) {
    case TokenKind::PipePipe:
      return BinaryRule{BinaryOp::Or, 1};
    case TokenKind::AmpAmp:
      return BinaryRule{BinaryOp::And, 2};
    case TokenKind::EqualEqual:
      return BinaryRule{BinaryOp::Equal, 3};
    case TokenKind::BangEqual:
      return BinaryRule{BinaryOp::NotEqual, 3};
    case TokenKind::Less:
      return BinaryRule{BinaryOp::Less, 4};
    case TokenKind::LessEqual:
      return BinaryRule{BinaryOp::LessEqual, 4};
    case TokenKind::Greater:
      return BinaryRule{BinaryOp::Greater, 4};
    case TokenKind::GreaterEqual:
      return BinaryRule{BinaryOp::GreaterEqual, 4};
    case TokenKind::Plus:
      return BinaryRule{BinaryOp::Add, 5};
    case TokenKind::Minus:
      return BinaryRule{BinaryOp::Subtract, 5};
    case TokenKind::Star:
      return BinaryRule{BinaryOp::Multiply, 6};
    case TokenKind::Slash:
      return BinaryRule{BinaryOp::Divide, 6};
    case TokenKind::Amp:
      return BinaryRule{BinaryOp::Intersect, 6};
    default:
      return std::nullopt;
  }
}

class Parser {
 public:
  Parser(std::vector<Token> tokens, std::vector<Diagnostic> diagnostics)
      : tokens_(std::move(tokens)) {
    result_.diagnostics = std::move(diagnostics);
  }

  ParseResult run() {
    skip_newlines();
    while (!check(TokenKind::EndOfFile)) {
      if (const auto statement = declaration()) {
        result_.ast.top_level.push_back(*statement);
        end_statement();
      }
      skip_newlines();
    }
    return std::move(result_);
  }

 private:
  // --- Token cursor ---------------------------------------------------------

  const Token& peek() const { return tokens_[position_]; }
  const Token& previous() const { return tokens_[position_ - 1]; }
  bool check(TokenKind kind) const { return peek().kind == kind; }

  const Token& advance() {
    if (!check(TokenKind::EndOfFile)) ++position_;
    return previous();
  }

  bool match(TokenKind kind) {
    if (!check(kind)) return false;
    advance();
    return true;
  }

  void skip_newlines() {
    while (check(TokenKind::Newline)) advance();
  }

  static bool starts_declaration(TokenKind kind) {
    return kind == TokenKind::KwLet || kind == TokenKind::KwParam || kind == TokenKind::KwFn ||
           kind == TokenKind::KwExport;
  }

  // --- Errors ---------------------------------------------------------------

  void report(std::string code, std::string message, Span span, std::string help = {}) {
    // A second error at the same place is a consequence of the first, not new information.
    if (!result_.diagnostics.empty() && result_.diagnostics.back().span.begin == span.begin) {
      return;
    }
    result_.diagnostics.push_back(
        Diagnostic{std::move(code), std::move(message), span, std::move(help)});
  }

  void report_expected(std::string_view what) {
    report("E0100",
           "expected " + std::string{what} + ", found " + std::string{describe(peek().kind)},
           peek().span);
  }

  // Consumes a token of the given kind, or reports what was found instead.
  std::optional<Span> expect(TokenKind kind) {
    if (check(kind)) return advance().span;
    report_expected(describe(kind));
    return std::nullopt;
  }

  // Skips to the end of the current statement.
  void synchronize() {
    while (!check(TokenKind::Newline) && !check(TokenKind::RBrace) &&
           !check(TokenKind::EndOfFile)) {
      advance();
    }
  }

  void end_statement() {
    if (check(TokenKind::Newline) || check(TokenKind::EndOfFile) || check(TokenKind::RBrace)) {
      return;
    }
    report_expected("the end of the line");
    // An unclosed '(' swallows the newline, leaving the cursor on the next statement.
    // Keep that statement rather than discarding it.
    if (!starts_declaration(peek().kind)) synchronize();
  }

  // Guards recursion depth. Every recursive path through the grammar calls this.
  bool enter() {
    if (depth_ >= kMaxDepth) {
      report("E0103", "expression is nested too deeply", peek().span);
      synchronize();
      return false;
    }
    ++depth_;
    return true;
  }

  // --- Tree construction ----------------------------------------------------

  template <typename Node>
  ExprId add_expr(Span span, Node node) {
    result_.ast.exprs.push_back(Expr{span, std::move(node)});
    return static_cast<ExprId>(result_.ast.exprs.size() - 1);
  }

  template <typename Node>
  StmtId add_stmt(Span span, Node node) {
    result_.ast.stmts.push_back(Stmt{span, std::move(node)});
    return static_cast<StmtId>(result_.ast.stmts.size() - 1);
  }

  Span span_of(ExprId id) const { return result_.ast.exprs[id].span; }

  ExprId error_expr() { return add_expr(Span{peek().span.begin, peek().span.begin}, ErrorExpr{}); }

  // --- Statements -----------------------------------------------------------

  std::optional<StmtId> declaration() {
    switch (peek().kind) {
      case TokenKind::KwLet:
        return let_statement();
      case TokenKind::KwParam:
        return param_statement();
      case TokenKind::KwFn:
        return fn_statement();
      case TokenKind::KwExport:
        return export_statement();
      default:
        report("E0102",
               "expected a declaration, found " + std::string{describe(peek().kind)},
               peek().span, "a program is made of 'let', 'param', 'fn' and 'export'");
        advance();  // always make progress, even on a stray '}'
        synchronize();
        return std::nullopt;
    }
  }

  std::optional<StmtId> let_statement() {
    const std::uint32_t start = advance().span.begin;  // 'let'
    const auto name = expect(TokenKind::Identifier);
    if (!name) return fail_statement();

    std::optional<Span> type;
    if (match(TokenKind::Colon)) {
      type = expect(TokenKind::Identifier);
      if (!type) return fail_statement();
    }
    if (!expect(TokenKind::Equal)) return fail_statement();

    const ExprId value = expression();
    return add_stmt(Span{start, span_of(value).end}, LetStmt{*name, type, value});
  }

  std::optional<StmtId> param_statement() {
    const std::uint32_t start = advance().span.begin;  // 'param'
    const auto name = expect(TokenKind::Identifier);
    if (!name || !expect(TokenKind::Equal)) return fail_statement();
    const ExprId default_value = expression();
    if (!expect(TokenKind::KwIn)) return fail_statement();
    const ExprId low = expression();
    if (!expect(TokenKind::DotDot)) return fail_statement();
    const ExprId high = expression();
    return add_stmt(Span{start, span_of(high).end}, ParamStmt{*name, default_value, low, high});
  }

  std::optional<StmtId> fn_statement() {
    const std::uint32_t start = advance().span.begin;  // 'fn'
    const auto name = expect(TokenKind::Identifier);
    if (!name || !expect(TokenKind::LParen)) return fail_statement();

    std::vector<FnParameter> parameters;
    while (!check(TokenKind::RParen)) {
      const auto parameter_name = expect(TokenKind::Identifier);
      if (!parameter_name || !expect(TokenKind::Colon)) return fail_statement();
      const auto parameter_type = expect(TokenKind::Identifier);
      if (!parameter_type) return fail_statement();
      parameters.push_back(FnParameter{*parameter_name, *parameter_type});
      if (!match(TokenKind::Comma)) break;
    }
    if (!expect(TokenKind::RParen) || !expect(TokenKind::Arrow)) return fail_statement();
    const auto return_type = expect(TokenKind::Identifier);
    if (!return_type) return fail_statement();
    if (!check(TokenKind::LBrace)) {
      report_expected("'{'");
      return fail_statement();
    }

    const ExprId body = block();
    return add_stmt(Span{start, span_of(body).end},
                    FnStmt{*name, std::move(parameters), *return_type, body});
  }

  std::optional<StmtId> export_statement() {
    const std::uint32_t start = advance().span.begin;  // 'export'
    const ExprId value = expression();
    return add_stmt(Span{start, span_of(value).end}, ExportStmt{value});
  }

  std::optional<StmtId> fail_statement() {
    synchronize();
    return std::nullopt;
  }

  // --- Expressions ----------------------------------------------------------

  ExprId expression(int min_precedence = 1) {
    if (!enter()) return error_expr();

    ExprId lhs = unary();
    for (;;) {
      const auto rule = binary_rule(peek().kind);
      if (!rule || rule->precedence < min_precedence) break;
      advance();
      skip_newlines();  // an operator at the end of a line continues onto the next
      const ExprId rhs = expression(rule->precedence + 1);
      lhs = add_expr(Span{span_of(lhs).begin, span_of(rhs).end}, BinaryExpr{rule->op, lhs, rhs});
    }

    --depth_;
    return lhs;
  }

  ExprId unary() {
    std::optional<UnaryOp> op;
    if (check(TokenKind::Minus)) op = UnaryOp::Negate;
    if (check(TokenKind::Bang)) op = UnaryOp::Not;
    if (!op) return postfix();

    if (!enter()) return error_expr();
    const std::uint32_t start = advance().span.begin;
    const ExprId operand = unary();
    --depth_;
    return add_expr(Span{start, span_of(operand).end}, UnaryExpr{*op, operand});
  }

  // A line that starts with '.' continues the expression on the line before it.
  bool at_method_continuation() const {
    std::size_t lookahead = position_;
    while (tokens_[lookahead].kind == TokenKind::Newline) ++lookahead;
    return lookahead != position_ && tokens_[lookahead].kind == TokenKind::Dot;
  }

  ExprId postfix() {
    ExprId expr = primary();
    for (;;) {
      if (at_method_continuation()) skip_newlines();

      if (match(TokenKind::Dot)) {
        const auto name = expect(TokenKind::Identifier);
        if (!name) return expr;
        expr = add_expr(Span{span_of(expr).begin, name->end}, MemberExpr{expr, *name});
      } else if (check(TokenKind::LParen)) {
        expr = call(expr);
      } else {
        return expr;
      }
    }
  }

  ExprId call(ExprId callee) {
    advance();  // '('
    std::vector<Argument> arguments;
    while (!check(TokenKind::RParen) && !check(TokenKind::EndOfFile)) {
      std::optional<Span> name;
      if (check(TokenKind::Identifier) && tokens_[position_ + 1].kind == TokenKind::Colon) {
        name = advance().span;
        advance();  // ':'
      }
      arguments.push_back(Argument{name, expression()});
      if (!match(TokenKind::Comma)) break;
    }
    const auto close = expect(TokenKind::RParen);
    const std::uint32_t end = close ? close->end : previous().span.end;
    return add_expr(Span{span_of(callee).begin, end}, CallExpr{callee, std::move(arguments)});
  }

  ExprId primary() {
    const Token& token = peek();
    switch (token.kind) {
      case TokenKind::Number:
        advance();
        return add_expr(token.span, NumberExpr{token.value, token.unit});
      case TokenKind::KwTrue:
      case TokenKind::KwFalse:
        advance();
        return add_expr(token.span, BoolExpr{token.kind == TokenKind::KwTrue});
      case TokenKind::Identifier:
        advance();
        return add_expr(token.span, NameExpr{});
      case TokenKind::LParen: {
        advance();
        const ExprId inner = expression();
        expect(TokenKind::RParen);
        return inner;
      }
      case TokenKind::LBrace:
        return block();
      case TokenKind::KwIf:
        return if_expression();
      case TokenKind::KwFor:
        return for_expression();
      default:
        report("E0101", "expected an expression, found " + std::string{describe(token.kind)},
               token.span);
        return error_expr();
    }
  }

  // `{ let ...  let ...  result }`
  ExprId block() {
    const std::uint32_t start = advance().span.begin;  // '{'
    std::vector<StmtId> statements;
    skip_newlines();
    while (check(TokenKind::KwLet)) {
      if (const auto statement = let_statement()) {
        statements.push_back(*statement);
        end_statement();
      }
      skip_newlines();
    }

    const ExprId result = expression();
    skip_newlines();
    if (!check(TokenKind::RBrace)) {
      report_expected("'}'");
      // Recover at the brace that closes this block, if there is one on the way.
      while (!check(TokenKind::RBrace) && !check(TokenKind::EndOfFile)) advance();
    }
    const std::uint32_t end = match(TokenKind::RBrace) ? previous().span.end : peek().span.begin;
    return add_expr(Span{start, end}, BlockExpr{std::move(statements), result});
  }

  ExprId branch() {
    if (check(TokenKind::LBrace)) return block();
    report_expected("'{'");
    return error_expr();
  }

  ExprId if_expression() {
    if (!enter()) return error_expr();
    const std::uint32_t start = advance().span.begin;  // 'if'
    const ExprId condition = expression();
    const ExprId then_branch = branch();
    ExprId else_branch;
    if (!check(TokenKind::KwElse)) {
      report("E0104", "expected 'else', found " + std::string{describe(peek().kind)}, peek().span,
             "an 'if' produces a value, so it always needs an 'else' branch");
      else_branch = error_expr();
    } else {
      advance();
      else_branch = check(TokenKind::KwIf) ? if_expression() : branch();
    }
    --depth_;
    return add_expr(Span{start, span_of(else_branch).end},
                    IfExpr{condition, then_branch, else_branch});
  }

  // `for i in first..last => body`
  ExprId for_expression() {
    const std::uint32_t start = advance().span.begin;  // 'for'
    const auto variable = expect(TokenKind::Identifier);
    if (!variable || !expect(TokenKind::KwIn)) return error_expr();
    const ExprId first = expression();
    if (!expect(TokenKind::DotDot)) return error_expr();
    const ExprId last = expression();
    if (!expect(TokenKind::FatArrow)) return error_expr();
    const ExprId body = expression();
    return add_expr(Span{start, span_of(body).end}, ForExpr{*variable, first, last, body});
  }

  std::vector<Token> tokens_;
  std::size_t position_ = 0;
  int depth_ = 0;
  ParseResult result_;
};

}  // namespace

ParseResult parse(std::string_view source) {
  LexResult lexed = lex(source);
  return Parser{std::move(lexed.tokens), std::move(lexed.diagnostics)}.run();
}

}  // namespace caliper
