#include "compile.hpp"

#include <cmath>
#include <unordered_map>
#include <utility>
#include <variant>

#include "ast.hpp"
#include "parser.hpp"
#include "shapes.hpp"

namespace caliper {
namespace {

// A loop longer than this is almost certainly a mistake, and would produce a
// distance expression too large to be useful.
constexpr double kMaxLoopIterations = 10000;

struct Scalar {
  NodeId node;
  Dimension dimension;
};

// The result of an expression that already reported an error. Anything computed
// from it stays silent, so one mistake produces one message.
struct Poison {};

using Value = std::variant<Poison, Scalar, bool, Shape, Profile>;

bool is_poison(const Value& value) { return std::holds_alternative<Poison>(value); }

Type type_of(const Value& value) {
  if (const auto* scalar = std::get_if<Scalar>(&value)) {
    return Type{Type::Kind::Scalar, scalar->dimension};
  }
  if (std::holds_alternative<bool>(value)) return kBoolType;
  if (std::holds_alternative<Profile>(value)) return kProfileType;
  return kShapeType;
}

NodeId node_of(const Value& value) { return std::get<Scalar>(value).node; }

// `+`, `-` and `&` on two solids or two outlines. Returns nothing for other operators.
template <typename Point>
std::optional<Value> combine(BinaryOp op, const Field<Point>& a, const Field<Point>& b) {
  switch (op) {
    case BinaryOp::Add:
      return Value{unite(a, b)};
    case BinaryOp::Subtract:
      return Value{subtract(a, b)};
    case BinaryOp::Intersect:
      return Value{intersect(a, b)};
    default:
      return std::nullopt;
  }
}

std::string quoted(std::string_view text) { return "'" + std::string{text} + "'"; }

class Evaluator {
 public:
  Evaluator(std::string_view source, ParseResult parsed, std::span<const double> overrides)
      : source_(source), ast_(std::move(parsed.ast)), overrides_(overrides) {
    program_.diagnostics = std::move(parsed.diagnostics);
  }

  Program run() {
    // A program that did not parse has missing statements. Evaluating what is left
    // would only report errors that are not really there.
    if (!program_.diagnostics.empty()) return std::move(program_);

    scopes_.emplace_back();
    for (const StmtId id : ast_.top_level) {
      if (const auto* fn = std::get_if<FnStmt>(&ast_.stmts[id].node)) declare_function(id, *fn);
    }
    for (const StmtId id : ast_.top_level) statement(id);

    if (!exported_) {
      const auto end = static_cast<std::uint32_t>(source_.size());
      report("E0207", "the program has no 'export'", Span{end, end},
             "add a line such as: export sphere(radius: 10mm)");
    }
    if (program_.diagnostics.empty()) {
      Graph& graph = program_.graph;
      program_.root = (*exported_shape_)(graph, Coords{graph.x(), graph.y(), graph.z()});
    }
    return std::move(program_);
  }

 private:
  // The arguments of one call, already evaluated. Each accessor claims an argument,
  // checks its type, and reports a problem at most once.
  class Arguments {
   public:
    struct Argument {
      std::optional<std::string_view> name;
      Value value;
      Span span;
      bool claimed = false;
    };

    Arguments(Evaluator& evaluator, std::string_view callee, Span call_span,
              std::vector<Argument> arguments)
        : evaluator_(evaluator),
          callee_(callee),
          call_span_(call_span),
          arguments_(std::move(arguments)) {
      for (std::size_t i = 0; i < arguments_.size(); ++i) {
        for (std::size_t j = 0; j < i; ++j) {
          if (arguments_[i].name && arguments_[i].name == arguments_[j].name) {
            fail("E0203", "argument " + quoted(*arguments_[i].name) + " is given twice",
                 arguments_[i].span);
            arguments_[i].claimed = true;
          }
        }
      }
    }

    std::optional<Value> required(std::string_view name, const Type& expected) {
      if (Argument* argument = find(name)) return checked(*argument, name, expected);

      // A value written without its name is the likelier mistake than a missing one.
      for (Argument& argument : arguments_) {
        if (argument.claimed || argument.name) continue;
        argument.claimed = true;
        fail("E0203", quoted(callee_) + " takes its arguments by name", argument.span,
             "write " + std::string{name} + ": in front of the value");
        return std::nullopt;
      }
      fail("E0203", quoted(callee_) + " is missing the argument " + quoted(name), call_span_,
           "write " + std::string{callee_} + "(" + std::string{name} + ": ...)");
      return std::nullopt;
    }

    std::optional<Value> optional(std::string_view name, const Type& expected) {
      if (Argument* argument = find(name)) return checked(*argument, name, expected);
      return std::nullopt;
    }

    // The next argument written without a name, e.g. the shape in `a.blend(b, ...)`.
    std::optional<Value> positional(std::string_view description, const Type& expected) {
      for (Argument& argument : arguments_) {
        if (!argument.claimed && !argument.name) return checked(argument, description, expected);
      }
      fail("E0203", quoted(callee_) + " is missing " + std::string{description}, call_span_);
      return std::nullopt;
    }

    // The next unnamed argument, which may measure anything: a length, an angle, ...
    std::optional<Scalar> positional_scalar(std::string_view description) {
      for (Argument& argument : arguments_) {
        if (argument.claimed || argument.name) continue;
        argument.claimed = true;
        if (is_poison(argument.value)) {
          ok_ = false;
          return std::nullopt;
        }
        if (const auto* scalar = std::get_if<Scalar>(&argument.value)) return *scalar;
        fail("E0204",
             "expected a number for " + std::string{description} + ", found " +
                 name(type_of(argument.value)),
             argument.span);
        return std::nullopt;
      }
      fail("E0203", quoted(callee_) + " is missing " + std::string{description}, call_span_);
      return std::nullopt;
    }

    // Reports arguments nothing asked for. Returns true if the whole call is valid,
    // in which case every `required` and `positional` result holds a value.
    bool finish() {
      for (const Argument& argument : arguments_) {
        if (argument.claimed) continue;
        if (argument.name) {
          fail("E0203", quoted(callee_) + " has no argument " + quoted(*argument.name),
               argument.span);
        } else {
          fail("E0203", quoted(callee_) + " takes its arguments by name", argument.span,
               "write each argument as name: value");
        }
      }
      return ok_;
    }

   private:
    Argument* find(std::string_view name) {
      for (Argument& argument : arguments_) {
        if (!argument.claimed && argument.name == name) return &argument;
      }
      return nullptr;
    }

    std::optional<Value> checked(Argument& argument, std::string_view label,
                                 const Type& expected) {
      argument.claimed = true;
      if (is_poison(argument.value)) {
        ok_ = false;
        return std::nullopt;
      }
      if (type_of(argument.value) != expected) {
        fail("E0204",
             "expected " + name(expected) + " for " + quoted(label) + ", found " +
                 name(type_of(argument.value)),
             argument.span);
        return std::nullopt;
      }
      return argument.value;
    }

    void fail(std::string code, std::string message, Span span, std::string help = {}) {
      evaluator_.report(std::move(code), std::move(message), span, std::move(help));
      ok_ = false;
    }

    Evaluator& evaluator_;
    std::string_view callee_;
    Span call_span_;
    std::vector<Argument> arguments_;
    bool ok_ = true;
  };

  using Scope = std::unordered_map<std::string_view, Value>;

  // --- Helpers --------------------------------------------------------------

  void report(std::string code, std::string message, Span span, std::string help = {}) {
    program_.diagnostics.push_back(
        Diagnostic{std::move(code), std::move(message), span, std::move(help)});
  }

  std::string_view text_of(Span span) const { return text(source_, span); }

  // Finds a binding. Inside a function only its own scopes and the top level are
  // visible, never the scopes of whoever called it.
  const Value* lookup(std::string_view name) const {
    for (std::size_t i = scopes_.size(); i-- > function_base_;) {
      if (const auto found = scopes_[i].find(name); found != scopes_[i].end()) {
        return &found->second;
      }
    }
    if (function_base_ > 0) {
      if (const auto found = scopes_[0].find(name); found != scopes_[0].end()) {
        return &found->second;
      }
    }
    return nullptr;
  }

  void define(Span name, Value value) {
    const auto [entry, inserted] = scopes_.back().try_emplace(text_of(name), std::move(value));
    if (!inserted) {
      report("E0205", quoted(text_of(name)) + " is already defined", name,
             "choose a different name");
    }
  }

  std::optional<Type> resolve_type(Span name) {
    if (const auto type = type_named(text_of(name))) return type;
    report("E0206", "unknown type " + quoted(text_of(name)), name,
           "types are Number, Length, Angle, Area, Volume, Bool and Shape");
    return std::nullopt;
  }

  // Computes a scalar now, using the current parameter values. Every parameter it
  // depends on becomes structural, because the program's shape now depends on it.
  double value_now(Scalar scalar) {
    std::vector<NodeId> pending{scalar.node};
    while (!pending.empty()) {
      const Node& node = program_.graph[pending.back()];
      pending.pop_back();
      switch (node.op) {
        case Op::Constant:
        case Op::X:
        case Op::Y:
        case Op::Z:
          break;
        case Op::Parameter:
          program_.parameters[node.parameter].structural = true;
          break;
        case Op::Negate:
        case Op::Abs:
        case Op::Sqrt:
        case Op::Sin:
        case Op::Cos:
          pending.push_back(node.a);
          break;
        case Op::Add:
        case Op::Subtract:
        case Op::Multiply:
        case Op::Divide:
        case Op::Min:
        case Op::Max:
          pending.push_back(node.a);
          pending.push_back(node.b);
          break;
      }
    }
    return evaluate(program_.graph, scalar.node, Point{}, parameter_values_);
  }

  // --- Statements -----------------------------------------------------------

  void declare_function(StmtId id, const FnStmt& fn) {
    const auto [entry, inserted] = functions_.try_emplace(text_of(fn.name), id);
    if (!inserted) {
      report("E0205", "function " + quoted(text_of(fn.name)) + " is already defined", fn.name);
    }
  }

  void statement(StmtId id) {
    const Stmt& stmt = ast_.stmts[id];
    if (const auto* let = std::get_if<LetStmt>(&stmt.node)) {
      let_statement(*let);
    } else if (const auto* param = std::get_if<ParamStmt>(&stmt.node)) {
      param_statement(*param);
    } else if (const auto* exported = std::get_if<ExportStmt>(&stmt.node)) {
      export_statement(*exported, stmt.span);
    }
    // Functions were declared before any statement ran.
  }

  void let_statement(const LetStmt& let) {
    Value value = eval(let.value);
    if (let.type && !is_poison(value)) {
      const auto declared = resolve_type(*let.type);
      if (!declared) {
        value = Poison{};
      } else if (type_of(value) != *declared) {
        report("E0204",
               quoted(text_of(let.name)) + " is declared as " + name(*declared) +
                   ", but its value is " + name(type_of(value)),
               ast_.exprs[let.value].span);
        value = Poison{};
      }
    }
    define(let.name, std::move(value));
  }

  // A plain number written in the program: not computed from another parameter.
  std::optional<Scalar> literal_scalar(ExprId id, std::string_view role) {
    const Value value = eval(id);
    if (is_poison(value)) return std::nullopt;
    const auto* scalar = std::get_if<Scalar>(&value);
    if (!scalar || program_.graph[scalar->node].op != Op::Constant) {
      report("E0211", "a param's " + std::string{role} + " must be a plain value",
             ast_.exprs[id].span, "for example: param wall = 2mm in 1mm..5mm");
      return std::nullopt;
    }
    return *scalar;
  }

  void param_statement(const ParamStmt& param) {
    const auto initial = literal_scalar(param.default_value, "default");
    const auto low = literal_scalar(param.low, "lower limit");
    const auto high = literal_scalar(param.high, "upper limit");
    if (!initial || !low || !high) {
      define(param.name, Poison{});
      return;
    }

    const Graph& graph = program_.graph;
    const double default_value = graph[initial->node].value;
    const double low_value = graph[low->node].value;
    const double high_value = graph[high->node].value;
    const Span range{ast_.exprs[param.low].span.begin, ast_.exprs[param.high].span.end};

    if (low->dimension != initial->dimension || high->dimension != initial->dimension) {
      report("E0211",
             "the range of " + quoted(text_of(param.name)) +
                 " must be in the same units as its default",
             range);
      define(param.name, Poison{});
      return;
    }
    if (!(low_value <= default_value && default_value <= high_value)) {
      report("E0211", "the default of " + quoted(text_of(param.name)) + " is outside its range",
             ast_.exprs[param.default_value].span);
      define(param.name, Poison{});
      return;
    }

    const auto index = static_cast<std::uint32_t>(program_.parameters.size());
    program_.parameters.push_back(Parameter{std::string{text_of(param.name)}, default_value,
                                            low_value, high_value, initial->dimension, false});
    parameter_values_.push_back(index < overrides_.size() ? overrides_[index] : default_value);
    define(param.name, Scalar{program_.graph.parameter(index), initial->dimension});
  }

  void export_statement(const ExportStmt& exported, Span span) {
    if (exported_) {
      report("E0207", "a program can only have one 'export'", span,
             "combine the shapes first, for example: export a + b");
      return;
    }
    exported_ = true;

    const Value value = eval(exported.value);
    if (is_poison(value)) return;
    if (const auto* shape = std::get_if<Shape>(&value)) {
      exported_shape_ = *shape;
    } else {
      const bool flat = std::holds_alternative<Profile>(value);
      report("E0204", "'export' needs a Shape, found " + name(type_of(value)),
             ast_.exprs[exported.value].span,
             flat ? "give the outline depth with .extrude(height: ...) or .revolve()" : "");
    }
  }

  // --- Expressions ----------------------------------------------------------

  Value eval(ExprId id) {
    const Expr& expr = ast_.exprs[id];
    return std::visit([&](const auto& node) { return eval(node, expr.span); }, expr.node);
  }

  Value eval(const NumberExpr& number, Span) {
    return Scalar{program_.graph.constant(to_canonical(number.value, number.unit)),
                  dimension_of(number.unit)};
  }

  Value eval(const BoolExpr& boolean, Span) { return boolean.value; }

  Value eval(const NameExpr&, Span span) {
    const std::string_view name = text_of(span);
    if (const Value* value = lookup(name)) return *value;
    if (functions_.contains(name)) {
      report("E0200", quoted(name) + " is a function", span,
             "call it: " + std::string{name} + "(...)");
    } else {
      report("E0200", "unknown name " + quoted(name), span);
    }
    return Poison{};
  }

  Value eval(const UnaryExpr& unary, Span span) {
    const Value operand = eval(unary.operand);
    if (is_poison(operand)) return operand;

    if (unary.op == UnaryOp::Negate) {
      if (const auto* scalar = std::get_if<Scalar>(&operand)) {
        return Scalar{program_.graph.unary(Op::Negate, scalar->node), scalar->dimension};
      }
    } else if (const auto* boolean = std::get_if<bool>(&operand)) {
      return !*boolean;
    }
    report("E0201",
           "cannot use '" + std::string{symbol(unary.op)} + "' on " + name(type_of(operand)), span);
    return Poison{};
  }

  Value eval(const BinaryExpr& binary, Span span) {
    const Value lhs = eval(binary.lhs);
    const Value rhs = eval(binary.rhs);
    if (is_poison(lhs) || is_poison(rhs)) return Poison{};

    if (const auto* a = std::get_if<Shape>(&lhs), *b = std::get_if<Shape>(&rhs); a && b) {
      if (const auto result = combine(binary.op, *a, *b)) return *result;
    } else if (const auto* c = std::get_if<Profile>(&lhs), *d = std::get_if<Profile>(&rhs);
               c && d) {
      if (const auto result = combine(binary.op, *c, *d)) return *result;
    } else if (const auto* x = std::get_if<Scalar>(&lhs), *y = std::get_if<Scalar>(&rhs);
               x && y) {
      if (const auto result = scalar_binary(binary.op, *x, *y)) return *result;
    } else if (const auto* p = std::get_if<bool>(&lhs), *q = std::get_if<bool>(&rhs); p && q) {
      switch (binary.op) {
        case BinaryOp::And:
          return *p && *q;
        case BinaryOp::Or:
          return *p || *q;
        case BinaryOp::Equal:
          return *p == *q;
        case BinaryOp::NotEqual:
          return *p != *q;
        default:
          break;
      }
    }

    report_mismatch(binary.op, type_of(lhs), type_of(rhs), span);
    return Poison{};
  }

  // Returns nothing if the operator does not apply to these two scalars.
  std::optional<Value> scalar_binary(BinaryOp op, Scalar lhs, Scalar rhs) {
    Graph& graph = program_.graph;
    const bool same_dimension = lhs.dimension == rhs.dimension;
    switch (op) {
      case BinaryOp::Add:
        if (!same_dimension) return std::nullopt;
        return Scalar{graph.binary(Op::Add, lhs.node, rhs.node), lhs.dimension};
      case BinaryOp::Subtract:
        if (!same_dimension) return std::nullopt;
        return Scalar{graph.binary(Op::Subtract, lhs.node, rhs.node), lhs.dimension};
      case BinaryOp::Multiply:
        return Scalar{graph.binary(Op::Multiply, lhs.node, rhs.node),
                      Dimension{lhs.dimension.length + rhs.dimension.length,
                                lhs.dimension.angle + rhs.dimension.angle}};
      case BinaryOp::Divide:
        return Scalar{graph.binary(Op::Divide, lhs.node, rhs.node),
                      Dimension{lhs.dimension.length - rhs.dimension.length,
                                lhs.dimension.angle - rhs.dimension.angle}};
      case BinaryOp::Intersect:
      case BinaryOp::And:
      case BinaryOp::Or:
        return std::nullopt;
      default:
        break;
    }

    // Comparisons produce a Bool, which must be known while compiling.
    if (!same_dimension) return std::nullopt;
    const double a = value_now(lhs);
    const double b = value_now(rhs);
    switch (op) {
      case BinaryOp::Equal:
        return a == b;
      case BinaryOp::NotEqual:
        return a != b;
      case BinaryOp::Less:
        return a < b;
      case BinaryOp::LessEqual:
        return a <= b;
      case BinaryOp::Greater:
        return a > b;
      default:
        return a >= b;
    }
  }

  void report_mismatch(BinaryOp op, const Type& lhs, const Type& rhs, Span span) {
    std::string message;
    if (op == BinaryOp::Add) {
      message = "cannot add " + name(lhs) + " and " + name(rhs);
    } else if (op == BinaryOp::Subtract) {
      message = "cannot subtract " + name(rhs) + " from " + name(lhs);
    } else {
      message = "cannot use '" + std::string{symbol(op)} + "' with " + name(lhs) + " and " +
                name(rhs);
    }

    std::string help;
    if (lhs.kind == Type::Kind::Scalar && rhs.kind == Type::Kind::Scalar) {
      help = "both sides must measure the same kind of thing";
    }
    report("E0201", std::move(message), span, std::move(help));
  }

  Value eval(const MemberExpr& member, Span span) {
    report("E0212", "a method must be called", span,
           "write ." + std::string{text_of(member.name)} + "(...)");
    return Poison{};
  }

  Value eval(const IfExpr& conditional, Span) {
    const Value condition = eval(conditional.condition);
    if (is_poison(condition)) return condition;
    if (const auto* chosen = std::get_if<bool>(&condition)) {
      return eval(*chosen ? conditional.then_branch : conditional.else_branch);
    }
    report("E0204", "an 'if' condition must be a Bool, found " + name(type_of(condition)),
           ast_.exprs[conditional.condition].span);
    return Poison{};
  }

  Value eval(const BlockExpr& block, Span) {
    scopes_.emplace_back();
    for (const StmtId id : block.statements) statement(id);
    Value result = eval(block.result);
    scopes_.pop_back();
    return result;
  }

  Value eval(const ForExpr&, Span span) {
    report("E0210", "a 'for' can only be used inside union(...)", span,
           "for example: union(for i in 0..6 => hole.rotate(z: i * 60deg))");
    return Poison{};
  }

  Value eval(const ErrorExpr&, Span) { return Poison{}; }

  // --- Calls ----------------------------------------------------------------

  Arguments arguments(std::string_view callee, const CallExpr& call, Span span) {
    std::vector<Arguments::Argument> evaluated;
    for (const Argument& argument : call.arguments) {
      std::optional<std::string_view> name;
      if (argument.name) name = text_of(*argument.name);
      evaluated.push_back({name, eval(argument.value), ast_.exprs[argument.value].span});
    }
    return Arguments{*this, callee, span, std::move(evaluated)};
  }

  Value eval(const CallExpr& call, Span span) {
    const Expr& callee = ast_.exprs[call.callee];
    if (const auto* member = std::get_if<MemberExpr>(&callee.node)) {
      return method_call(*member, call, span);
    }
    if (!std::holds_alternative<NameExpr>(callee.node)) {
      report("E0212", "this expression is not a function", callee.span);
      return Poison{};
    }

    const std::string_view name = text_of(callee.span);
    if (name == "union") return union_call(call, span);
    if (const auto function = functions_.find(name); function != functions_.end()) {
      return function_call(function->second, call, span);
    }
    if (const auto solid = solid_call(name, call, span)) return *solid;
    if (const auto outline = outline_call(name, call, span)) return *outline;
    if (const auto number = math_call(name, call, span)) return *number;

    if (lookup(name)) {
      report("E0202", quoted(name) + " is not a function", callee.span);
    } else {
      report("E0202", "unknown function " + quoted(name), callee.span,
             "shapes are sphere, box, cylinder, cone and torus; "
             "outlines are circle, rect and polygon");
    }
    return Poison{};
  }

  // An optional rounding or size argument that defaults to zero.
  NodeId or_zero(const std::optional<Value>& value) {
    return value ? node_of(*value) : program_.graph.constant(0.0);
  }

  // The built-in solids. Returns nothing if `name` is not one of them.
  std::optional<Value> solid_call(std::string_view name, const CallExpr& call, Span span) {
    if (name == "sphere") {
      Arguments args = arguments(name, call, span);
      const auto radius = args.required("radius", kLengthType);
      if (!args.finish()) return Poison{};
      return sphere(node_of(*radius));
    }
    if (name == "box") {
      Arguments args = arguments(name, call, span);
      const auto x = args.required("x", kLengthType);
      const auto y = args.required("y", kLengthType);
      const auto z = args.required("z", kLengthType);
      const auto round = args.optional("round", kLengthType);
      if (!args.finish()) return Poison{};
      return box(node_of(*x), node_of(*y), node_of(*z), or_zero(round));
    }
    if (name == "cylinder") {
      Arguments args = arguments(name, call, span);
      const auto radius = args.required("radius", kLengthType);
      const auto height = args.required("height", kLengthType);
      const auto round = args.optional("round", kLengthType);
      if (!args.finish()) return Poison{};
      return cylinder(node_of(*radius), node_of(*height), or_zero(round));
    }
    if (name == "cone") {
      Arguments args = arguments(name, call, span);
      const auto radius = args.required("radius", kLengthType);
      const auto height = args.required("height", kLengthType);
      const auto top = args.optional("top", kLengthType);  // radius of a flat top
      if (!args.finish()) return Poison{};
      return cone(node_of(*radius), or_zero(top), node_of(*height));
    }
    if (name == "torus") {
      Arguments args = arguments(name, call, span);
      const auto ring = args.required("ring", kLengthType);
      const auto tube = args.required("tube", kLengthType);
      if (!args.finish()) return Poison{};
      return torus(node_of(*ring), node_of(*tube));
    }
    return std::nullopt;
  }

  // The built-in outlines. Returns nothing if `name` is not one of them.
  std::optional<Value> outline_call(std::string_view name, const CallExpr& call, Span span) {
    if (name == "circle") {
      Arguments args = arguments(name, call, span);
      const auto radius = args.required("radius", kLengthType);
      if (!args.finish()) return Poison{};
      return circle(node_of(*radius));
    }
    if (name == "rect") {
      Arguments args = arguments(name, call, span);
      const auto x = args.required("x", kLengthType);
      const auto y = args.required("y", kLengthType);
      const auto round = args.optional("round", kLengthType);
      if (!args.finish()) return Poison{};
      return rectangle(node_of(*x), node_of(*y), or_zero(round));
    }
    if (name == "polygon") {
      Arguments args = arguments(name, call, span);
      const auto sides = args.required("sides", kNumberType);
      const auto radius = args.required("radius", kLengthType);
      if (!args.finish()) return Poison{};

      // The number of edges decides how the shape is built, so it is needed now.
      const double count = value_now(std::get<Scalar>(*sides));
      if (count != std::floor(count) || count < 3 || count > 360) {
        report("E0213", "a polygon needs a whole number of sides, from 3 to 360", span);
        return Poison{};
      }
      return polygon(static_cast<int>(count), node_of(*radius));
    }
    return std::nullopt;
  }

  // The built-in math functions. Returns nothing if `name` is not one of them.
  std::optional<Value> math_call(std::string_view name, const CallExpr& call, Span span) {
    Graph& graph = program_.graph;
    if (name == "sin" || name == "cos") {
      Arguments args = arguments(name, call, span);
      const auto angle = args.positional("an angle", kAngleType);
      if (!args.finish()) return Poison{};
      return Scalar{graph.unary(name == "sin" ? Op::Sin : Op::Cos, node_of(*angle)), kNumber};
    }
    if (name == "abs") {
      Arguments args = arguments(name, call, span);
      const auto value = args.positional_scalar("a value");
      if (!args.finish()) return Poison{};
      return Scalar{graph.unary(Op::Abs, value->node), value->dimension};
    }
    if (name == "sqrt") {
      Arguments args = arguments(name, call, span);
      const auto value = args.positional_scalar("a value");
      if (!args.finish()) return Poison{};
      const Dimension dimension = value->dimension;
      if (dimension.length % 2 != 0 || dimension.angle % 2 != 0) {
        report("E0204",
               "cannot take the square root of " +
                   caliper::name(Type{Type::Kind::Scalar, dimension}),
               span, "the square root of an Area is a Length");
        return Poison{};
      }
      return Scalar{graph.unary(Op::Sqrt, value->node),
                    Dimension{dimension.length / 2, dimension.angle / 2}};
    }
    if (name == "min" || name == "max") {
      Arguments args = arguments(name, call, span);
      const auto first = args.positional_scalar("a first value");
      const auto second = args.positional_scalar("a second value");
      if (!args.finish()) return Poison{};
      if (first->dimension != second->dimension) {
        report("E0201",
               "cannot compare " + caliper::name(Type{Type::Kind::Scalar, first->dimension}) +
                   " and " + caliper::name(Type{Type::Kind::Scalar, second->dimension}),
               span, "both sides must measure the same kind of thing");
        return Poison{};
      }
      return Scalar{graph.binary(name == "min" ? Op::Min : Op::Max, first->node, second->node),
                    first->dimension};
    }
    return std::nullopt;
  }

  Value method_call(const MemberExpr& member, const CallExpr& call, Span span) {
    const Value object = eval(member.object);
    if (is_poison(object)) return object;

    const std::string_view method = text_of(member.name);
    if (const auto* shape = std::get_if<Shape>(&object)) {
      if (const auto result = shape_method(*shape, method, call, span)) return *result;
      report("E0212", "a Shape has no method " + quoted(method), member.name,
             "shape methods are move, rotate, scale, blend, offset, shell and mirror_x/y/z");
    } else if (const auto* profile = std::get_if<Profile>(&object)) {
      if (const auto result = profile_method(*profile, method, call, span)) return *result;
      report("E0212", "a Profile has no method " + quoted(method), member.name,
             "outline methods are move, rotate, blend, offset, extrude and revolve");
    } else {
      report("E0212", name(type_of(object)) + " has no method " + quoted(method), member.name);
    }
    return Poison{};
  }

  // Returns nothing if `method` is not a method of Shape.
  std::optional<Value> shape_method(const Shape& shape, std::string_view method,
                                    const CallExpr& call, Span span) {
    Arguments args = arguments(method, call, span);
    if (method == "move") {
      const auto x = args.optional("x", kLengthType);
      const auto y = args.optional("y", kLengthType);
      const auto z = args.optional("z", kLengthType);
      if (!args.finish()) return Poison{};
      return move(shape, or_zero(x), or_zero(y), or_zero(z));
    }
    if (method == "rotate") {
      const auto x = args.optional("x", kAngleType);
      const auto y = args.optional("y", kAngleType);
      const auto z = args.optional("z", kAngleType);
      if (!args.finish()) return Poison{};
      // Applied in the order x, then y, then z.
      Shape result = shape;
      if (x) result = rotate_x(std::move(result), node_of(*x));
      if (y) result = rotate_y(std::move(result), node_of(*y));
      if (z) result = rotate_z(std::move(result), node_of(*z));
      return result;
    }
    if (method == "scale") {
      const auto by = args.required("by", kNumberType);
      if (!args.finish()) return Poison{};
      return scale(shape, node_of(*by));
    }
    if (method == "blend") {
      const auto other = args.positional("the shape to blend with", kShapeType);
      const auto radius = args.required("radius", kLengthType);
      if (!args.finish()) return Poison{};
      return blend(shape, std::get<Shape>(*other), node_of(*radius));
    }
    if (method == "offset") {
      const auto by = args.required("by", kLengthType);
      if (!args.finish()) return Poison{};
      return offset(shape, node_of(*by));
    }
    if (method == "shell") {
      const auto thickness = args.required("thickness", kLengthType);
      if (!args.finish()) return Poison{};
      return shell(shape, node_of(*thickness));
    }
    if (method == "mirror_x" || method == "mirror_y" || method == "mirror_z") {
      if (!args.finish()) return Poison{};
      if (method == "mirror_x") return mirror_x(shape);
      if (method == "mirror_y") return mirror_y(shape);
      return mirror_z(shape);
    }
    return std::nullopt;
  }

  // Returns nothing if `method` is not a method of Profile.
  std::optional<Value> profile_method(const Profile& profile, std::string_view method,
                                      const CallExpr& call, Span span) {
    Arguments args = arguments(method, call, span);
    if (method == "move") {
      const auto x = args.optional("x", kLengthType);
      const auto y = args.optional("y", kLengthType);
      if (!args.finish()) return Poison{};
      return move(profile, or_zero(x), or_zero(y));
    }
    if (method == "rotate") {
      const auto by = args.required("by", kAngleType);
      if (!args.finish()) return Poison{};
      return rotate(profile, node_of(*by));
    }
    if (method == "blend") {
      const auto other = args.positional("the outline to blend with", kProfileType);
      const auto radius = args.required("radius", kLengthType);
      if (!args.finish()) return Poison{};
      return blend(profile, std::get<Profile>(*other), node_of(*radius));
    }
    if (method == "offset") {
      const auto by = args.required("by", kLengthType);
      if (!args.finish()) return Poison{};
      return offset(profile, node_of(*by));
    }
    if (method == "extrude") {
      const auto height = args.required("height", kLengthType);
      if (!args.finish()) return Poison{};
      return extrude(profile, node_of(*height));
    }
    if (method == "revolve") {
      if (!args.finish()) return Poison{};
      return revolve(profile);
    }
    return std::nullopt;
  }

  // `union(a, b, c)` or `union(for i in first..last => shape)`
  Value union_call(const CallExpr& call, Span span) {
    if (call.arguments.size() == 1 && !call.arguments[0].name) {
      const Expr& only = ast_.exprs[call.arguments[0].value];
      if (const auto* loop = std::get_if<ForExpr>(&only.node)) return union_loop(*loop);
    }

    if (call.arguments.empty()) {
      report("E0203", "'union' needs at least one shape", span);
      return Poison{};
    }
    Arguments args = arguments("union", call, span);
    std::vector<Shape> shapes;
    for (std::size_t i = 0; i < call.arguments.size(); ++i) {
      if (call.arguments[i].name) continue;  // reported by finish()
      if (const auto shape = args.positional("a shape", kShapeType)) {
        shapes.push_back(std::get<Shape>(*shape));
      }
    }
    if (!args.finish()) return Poison{};

    Shape result = shapes.front();
    for (std::size_t i = 1; i < shapes.size(); ++i) result = unite(std::move(result), shapes[i]);
    return result;
  }

  std::optional<double> loop_bound(ExprId id) {
    const Value value = eval(id);
    if (is_poison(value)) return std::nullopt;
    const auto* scalar = std::get_if<Scalar>(&value);
    if (scalar && scalar->dimension == kNumber) {
      const double bound = value_now(*scalar);
      if (bound == std::floor(bound)) return bound;
    }
    report("E0209", "a loop range must use whole numbers", ast_.exprs[id].span,
           "for example: for i in 0..6");
    return std::nullopt;
  }

  Value union_loop(const ForExpr& loop) {
    const auto first = loop_bound(loop.first);
    if (!first) return Poison{};
    const auto last = loop_bound(loop.last);
    if (!last) return Poison{};
    if (*last - *first > kMaxLoopIterations) {
      report("E0209", "a loop cannot repeat more than 10000 times",
             Span{ast_.exprs[loop.first].span.begin, ast_.exprs[loop.last].span.end});
      return Poison{};
    }

    Shape result = empty();
    bool ok = true;
    for (double i = *first; i < *last && ok; ++i) {
      scopes_.emplace_back();
      define(loop.variable, Scalar{program_.graph.constant(i), kNumber});
      const Value body = eval(loop.body);
      scopes_.pop_back();

      if (const auto* shape = std::get_if<Shape>(&body)) {
        result = i == *first ? *shape : unite(std::move(result), *shape);
      } else {
        if (!is_poison(body)) {
          report("E0204", "each step of a union must be a Shape, found " + name(type_of(body)),
                 ast_.exprs[loop.body].span);
        }
        ok = false;  // the same mistake would repeat on every step
      }
    }
    return ok ? Value{result} : Value{Poison{}};
  }

  Value function_call(StmtId id, const CallExpr& call, Span span) {
    const FnStmt& fn = std::get<FnStmt>(ast_.stmts[id].node);
    const std::string_view function_name = text_of(fn.name);

    for (const StmtId active : active_calls_) {
      if (active == id) {
        report("E0208", "function " + quoted(function_name) + " calls itself", span,
               "recursion is not supported; use union(for ...) to repeat a shape");
        return Poison{};
      }
    }

    Arguments args = arguments(function_name, call, span);
    Scope locals;
    bool types_ok = true;
    for (const FnParameter& parameter : fn.parameters) {
      const auto type = resolve_type(parameter.type);
      if (!type) {
        types_ok = false;
        continue;
      }
      if (auto value = args.required(text_of(parameter.name), *type)) {
        locals.insert_or_assign(text_of(parameter.name), std::move(*value));
      }
    }
    const auto return_type = resolve_type(fn.return_type);
    if (!args.finish() || !types_ok || !return_type) return Poison{};

    const std::size_t caller_base = function_base_;
    function_base_ = scopes_.size();
    scopes_.push_back(std::move(locals));
    active_calls_.push_back(id);

    const Value result = eval(fn.body);

    active_calls_.pop_back();
    scopes_.resize(function_base_);
    function_base_ = caller_base;

    if (!is_poison(result) && type_of(result) != *return_type) {
      report("E0204",
             "function " + quoted(function_name) + " is declared to return " + name(*return_type) +
                 ", but its body produces " + name(type_of(result)),
             ast_.exprs[fn.body].span);
      return Poison{};
    }
    return result;
  }

  std::string_view source_;
  Ast ast_;
  std::span<const double> overrides_;

  Program program_;
  std::vector<double> parameter_values_;  // current value of each parameter

  std::vector<Scope> scopes_;       // scopes_[0] is the top level
  std::size_t function_base_ = 0;   // first scope of the function being evaluated
  std::unordered_map<std::string_view, StmtId> functions_;
  std::vector<StmtId> active_calls_;

  bool exported_ = false;
  Shape exported_shape_;
};

}  // namespace

Program compile(std::string_view source, std::span<const double> parameter_values) {
  return Evaluator{source, parse(source), parameter_values}.run();
}

}  // namespace caliper
