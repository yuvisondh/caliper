#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "source.hpp"
#include "token.hpp"

namespace caliper {

// Nodes live in flat vectors owned by the Ast and refer to each other by index.
using ExprId = std::uint32_t;
using StmtId = std::uint32_t;

enum class UnaryOp : std::uint8_t { Negate, Not };

enum class BinaryOp : std::uint8_t {
  Add,
  Subtract,
  Multiply,
  Divide,
  Intersect,
  Equal,
  NotEqual,
  Less,
  LessEqual,
  Greater,
  GreaterEqual,
  And,
  Or,
};

struct NumberExpr {
  double value;
  Unit unit;
};

struct BoolExpr {
  bool value;
};

// A reference to a binding. The name is the text of the expression's span.
struct NameExpr {};

struct UnaryExpr {
  UnaryOp op;
  ExprId operand;
};

struct BinaryExpr {
  BinaryOp op;
  ExprId lhs;
  ExprId rhs;
};

struct Argument {
  std::optional<Span> name;  // set for `name: value`
  ExprId value;
};

struct CallExpr {
  ExprId callee;
  std::vector<Argument> arguments;
};

// `object.name`
struct MemberExpr {
  ExprId object;
  Span name;
};

struct IfExpr {
  ExprId condition;
  ExprId then_branch;
  ExprId else_branch;
};

// `{ let a = ...; result }`
struct BlockExpr {
  std::vector<StmtId> statements;
  ExprId result;
};

// `for variable in first..last => body`
struct ForExpr {
  Span variable;
  ExprId first;
  ExprId last;
  ExprId body;
};

// Stands in for an expression that failed to parse.
struct ErrorExpr {};

struct Expr {
  Span span;
  std::variant<NumberExpr, BoolExpr, NameExpr, UnaryExpr, BinaryExpr, CallExpr, MemberExpr, IfExpr,
               BlockExpr, ForExpr, ErrorExpr>
      node;
};

struct LetStmt {
  Span name;
  std::optional<Span> type;
  ExprId value;
};

// `param name = default_value in low..high`
struct ParamStmt {
  Span name;
  ExprId default_value;
  ExprId low;
  ExprId high;
};

struct FnParameter {
  Span name;
  Span type;
};

struct FnStmt {
  Span name;
  std::vector<FnParameter> parameters;
  Span return_type;
  ExprId body;
};

struct ExportStmt {
  ExprId value;
};

struct Stmt {
  Span span;
  std::variant<LetStmt, ParamStmt, FnStmt, ExportStmt> node;
};

struct Ast {
  std::vector<Expr> exprs;
  std::vector<Stmt> stmts;
  std::vector<StmtId> top_level;
};

// The source spelling of an operator, e.g. "+".
std::string_view symbol(UnaryOp op);
std::string_view symbol(BinaryOp op);

// Renders the tree as S-expressions, one top-level statement per line. Used by tests.
std::string dump(const Ast& ast, std::string_view source);

}  // namespace caliper
