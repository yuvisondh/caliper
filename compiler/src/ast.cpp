#include "ast.hpp"

#include <array>
#include <charconv>

namespace caliper {
namespace {

std::string_view symbol(UnaryOp op) {
  switch (op) {
    case UnaryOp::Negate:
      return "-";
    case UnaryOp::Not:
      return "!";
  }
  return "?";
}

std::string_view symbol(BinaryOp op) {
  switch (op) {
    case BinaryOp::Add:
      return "+";
    case BinaryOp::Subtract:
      return "-";
    case BinaryOp::Multiply:
      return "*";
    case BinaryOp::Divide:
      return "/";
    case BinaryOp::Intersect:
      return "&";
    case BinaryOp::Equal:
      return "==";
    case BinaryOp::NotEqual:
      return "!=";
    case BinaryOp::Less:
      return "<";
    case BinaryOp::LessEqual:
      return "<=";
    case BinaryOp::Greater:
      return ">";
    case BinaryOp::GreaterEqual:
      return ">=";
    case BinaryOp::And:
      return "&&";
    case BinaryOp::Or:
      return "||";
  }
  return "?";
}

class Dumper {
 public:
  Dumper(const Ast& ast, std::string_view source) : ast_(ast), source_(source) {}

  std::string run() {
    for (const StmtId id : ast_.top_level) {
      stmt(id);
      out_ += '\n';
    }
    return std::move(out_);
  }

 private:
  void name(Span span) { out_ += text(source_, span); }

  void number(double value) {
    std::array<char, 32> buffer;
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    out_.append(buffer.data(), result.ptr);
  }

  void stmt(StmtId id) {
    std::visit([this](const auto& node) { (*this)(node); }, ast_.stmts[id].node);
  }

  void expr(ExprId id) {
    const Expr& expr = ast_.exprs[id];
    if (std::holds_alternative<NameExpr>(expr.node)) {
      name(expr.span);
      return;
    }
    std::visit([this](const auto& node) { (*this)(node); }, expr.node);
  }

  void operator()(const LetStmt& node) {
    out_ += "(let ";
    name(node.name);
    if (node.type) {
      out_ += " : ";
      name(*node.type);
    }
    out_ += ' ';
    expr(node.value);
    out_ += ')';
  }

  void operator()(const ParamStmt& node) {
    out_ += "(param ";
    name(node.name);
    out_ += ' ';
    expr(node.default_value);
    out_ += ' ';
    expr(node.low);
    out_ += ' ';
    expr(node.high);
    out_ += ')';
  }

  void operator()(const FnStmt& node) {
    out_ += "(fn ";
    name(node.name);
    out_ += " (";
    for (std::size_t i = 0; i < node.parameters.size(); ++i) {
      if (i > 0) out_ += ' ';
      name(node.parameters[i].name);
      out_ += ':';
      name(node.parameters[i].type);
    }
    out_ += ") ";
    name(node.return_type);
    out_ += ' ';
    expr(node.body);
    out_ += ')';
  }

  void operator()(const ExportStmt& node) {
    out_ += "(export ";
    expr(node.value);
    out_ += ')';
  }

  void operator()(const NumberExpr& node) {
    number(node.value);
    out_ += suffix(node.unit);
  }

  void operator()(const BoolExpr& node) { out_ += node.value ? "true" : "false"; }

  void operator()(const NameExpr&) {}  // handled in expr(), which has the span

  void operator()(const UnaryExpr& node) {
    out_ += '(';
    out_ += symbol(node.op);
    out_ += ' ';
    expr(node.operand);
    out_ += ')';
  }

  void operator()(const BinaryExpr& node) {
    out_ += '(';
    out_ += symbol(node.op);
    out_ += ' ';
    expr(node.lhs);
    out_ += ' ';
    expr(node.rhs);
    out_ += ')';
  }

  void operator()(const CallExpr& node) {
    out_ += "(call ";
    expr(node.callee);
    for (const Argument& argument : node.arguments) {
      out_ += ' ';
      if (argument.name) {
        name(*argument.name);
        out_ += ':';
      }
      expr(argument.value);
    }
    out_ += ')';
  }

  void operator()(const MemberExpr& node) {
    out_ += "(. ";
    expr(node.object);
    out_ += ' ';
    name(node.name);
    out_ += ')';
  }

  void operator()(const IfExpr& node) {
    out_ += "(if ";
    expr(node.condition);
    out_ += ' ';
    expr(node.then_branch);
    out_ += ' ';
    expr(node.else_branch);
    out_ += ')';
  }

  void operator()(const BlockExpr& node) {
    out_ += "(block";
    for (const StmtId id : node.statements) {
      out_ += ' ';
      stmt(id);
    }
    out_ += ' ';
    expr(node.result);
    out_ += ')';
  }

  void operator()(const ForExpr& node) {
    out_ += "(for ";
    name(node.variable);
    out_ += ' ';
    expr(node.first);
    out_ += ' ';
    expr(node.last);
    out_ += ' ';
    expr(node.body);
    out_ += ')';
  }

  void operator()(const ErrorExpr&) { out_ += "<error>"; }

  const Ast& ast_;
  std::string_view source_;
  std::string out_;
};

}  // namespace

std::string dump(const Ast& ast, std::string_view source) { return Dumper{ast, source}.run(); }

}  // namespace caliper
