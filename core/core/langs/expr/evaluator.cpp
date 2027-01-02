/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/expr/evaluator.hpp"
#include "core/langs/expr/options.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <utility>
#include "core/langs/expr/traversal.hpp"
#include "core/macros.hpp"
#include "core/math/bitmanip/arithmetic.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace {
using namespace pepp::tc::expr;
using Integer = pepp::tc::expr::Integer;
using enum Signedness;

// How to read t's bits when an operator needs a sign.
Signedness resolve_typeof_bits(Type t, Type other, Type default_type) {
  if (t.sign != Bits) return t.sign;
  if (other.sign != Bits) return other.sign;
  return default_type.sign;
}

Type int_type(Type default_type) { return {default_type.bits, Signed}; }

// C's integer promotion rules. Anything narrower than int becomes a (signed) int.
// If the value is (untyped) bits, then infer the sign from its partner or the default.
Type promote(Type t, Type other, Type default_type) {
  const auto sign = resolve_typeof_bits(t, other, default_type);
  if (t.bits >= default_type.bits) return {t.bits, sign};
  return {default_type.bits, t.sign == Bits ? sign : Signed};
}

// C's usual arithmetic conversions on two signed or unsigned types.
Type usual(Type a, Type b) {
  if (a.sign == b.sign) return {std::max(a.bits, b.bits), a.sign};
  if (a.sign != Unsigned) std::swap(a, b); // Now a is unsigned and b signed.
  return a.bits >= b.bits ? a : b;         // A wider signed type holds every value of the unsigned one.
}

bool needs_sign(BinaryOp op) {
  using enum BinaryOp;
  switch (op) {
  case Divide: [[fallthrough]];
  case Modulo: [[fallthrough]];
  case ShiftRight: [[fallthrough]];
  case Less: [[fallthrough]];
  case LessEqual: [[fallthrough]];
  case Greater: [[fallthrough]];
  case GreaterEqual: return true;
  default: return false;
  }
}

struct OperationTypes {
  // The type of the input operand(s) and the type of the result.
  Type operand, result;
};

OperationTypes operation_types(UnaryOp op, Type t, Type default_type) {
  if (op == UnaryOp::LogicalNot) return {t, int_type(default_type)};
  // If input is larger than int, keep its sign. Otherwise we follow C's integer promotion rules
  const auto converted = t.bits >= default_type.bits ? t : promote(t, t, default_type);
  // Unary minus (signed negation) forces the result to be signed.
  const auto result = op == UnaryOp::Minus ? Type{converted.bits, Signed} : converted;
  return {converted, result};
}

OperationTypes operation_types(BinaryOp op, Type a, Type b, Type default_type) {
  using enum BinaryOp;
  // Comparisons against 0, so we can just work on ints.
  if (is_logical_op(op)) return {int_type(default_type), int_type(default_type)};
  if (op == ShiftLeft || op == ShiftRight) {
    // Promote shift amount to be the same as the value's type. Shifts are < 64 bits, which would fit even in an i8!
    const auto lhs = op == ShiftLeft && a.bits >= default_type.bits ? a : promote(a, a, default_type);
    return {lhs, lhs};
  }
  // (bit x bit) inputs retain their non-signedness if they can dodge integer promotion (by being sufficiently large),
  // are the same size, and when the operator doesn't care about its inputs' signedness.
  const bool sign_agnostic = a == b && a.sign == Bits && a.bits >= default_type.bits && !needs_sign(op);
  const auto common = sign_agnostic ? a : usual(promote(a, b, default_type), promote(b, a, default_type));
  return {common, is_comparison_op(op) ? int_type(default_type) : common};
}

// Widen or truncate v to the destination type with the appropriate masking or sign/0 extension.
// Bit inputs 0- or sign-extend according to the destination type's signedness
Value convert(Value v, Type to) {
  const auto sign = v.type.sign == Bits ? to.sign : v.type.sign;
  const u64 widened = sign == Signed ? bits::sign_extend(v.bits, v.type.bits / 8) : v.bits;
  return {widened & bits::mask(to.bits / 8), to};
}

Value make(u64 value, Type type) { return {value & bits::mask(type.bits / 8), type}; }

NullaryError code_of(bits::IntegerError error) {
  switch (error) {
  case bits::IntegerError::DivisionByZero: return NullaryError::Evaluation_DivisionByZero;
  case bits::IntegerError::Overflow: return NullaryError::Evaluation_SignedDivisionOverflow;
  case bits::IntegerError::ShiftOutOfRange: return NullaryError::Evaluation_ShiftOutOfRange;
  }
  PEPP_UNREACHABLE();
}

std::expected<Value, NullaryError> make(std::expected<u64, bits::IntegerError> result, Type type) {
  return result.transform([type](u64 value) { return make(value, type); }).transform_error(code_of);
}

using Result = std::expected<Value, EvaluationError>;

// Omits && and ||, since reordering their operands would change what short-circuiting evaluates.
constexpr std::array<AssociativeOp, 5> associative_ops{{
    {BinaryOp::Add, BinaryOp::Subtract, 0},
    {BinaryOp::Multiply, std::nullopt, 1},
    {BinaryOp::BitAnd, std::nullopt, ~u64{0}},
    {BinaryOp::BitOr, std::nullopt, 0},
    {BinaryOp::BitXor, std::nullopt, 0},
}};

// A chain of one associative operator, with its constant operands sorted first.
struct Chain {
  const AssociativeOp *op;
  std::vector<ChainOperand> terms;
};

// Returns the reorderable chain rooted at a node, or nullopt if there is none.
std::optional<Chain> reorderable_chain(const Tree &tree, NodeId id, std::span<const Type> types,
                                       std::span<const Result> values) {
  using namespace bits;
  const auto op = std::ranges::find_if(
      associative_ops, [&](const AssociativeOp &candidate) { return any(tree.kinds()[id] & candidate.kinds()); });
  if (op == associative_ops.end()) return std::nullopt;
  auto terms = linearize(tree, id, *op);
  // Reordering operands of different widths can change the result.
  const auto same_width = [&](const ChainOperand &term) { return types[term.id].bits == types[id].bits; };
  if (!std::ranges::all_of(terms, same_width)) return std::nullopt;
  // A leading non-inverted constant saves adding the identity.
  const auto rank = [&](const ChainOperand &term) { return values[term.id] ? (term.inverted ? 1 : 0) : 2; };
  std::ranges::stable_sort(terms, {}, rank);
  return Chain{&*op, std::move(terms)};
}

// Returns a literal or folded constant as written, and replaces any other node with its value.
Node constant_node(const Node &node, Value value) {
  using namespace bits;
  if (any(kind(node) & Kind::Constant)) return node;
  return FoldedConstant{value};
}

// Combines a chain's constant operands into one node, or returns nullopt if there are none.
std::optional<Node> chain_constant(const Tree &tree, const Chain &chain, Type type, Type default_type,
                                   std::span<const Result> values) {
  const auto &[op, terms] = chain;
  const auto has_value = [&](const ChainOperand &term) { return values[term.id].has_value(); };
  const auto count = std::ranges::count_if(terms, has_value);
  if (count == 0) return std::nullopt;
  const auto &first = terms.front();
  if (count == 1 && !first.inverted) return constant_node(tree[first.id], *values[first.id]);
  // An inverted constant needs a left operand, so start from the identity.
  Value ret = first.inverted ? make(op->identity, type) : *values[first.id];
  for (const auto &term : std::span(terms).first(count).subspan(first.inverted ? 0 : 1))
    ret = apply(term.inverted ? *op->inverse : op->op, ret, *values[term.id], default_type).value();
  return FoldedConstant{ret};
}

// Extends a chain by one operand and returns its new root.
NodeId append_operand(Tree &tree, std::optional<NodeId> root, const AssociativeOp &op, bool inverted, NodeId operand) {
  if (!root) return operand;
  return tree.add(Binary{inverted ? *op.inverse : op.op, *root, operand});
}

// A symbol's value via value_of or nullopt if none.
std::optional<Value> value_in(const ValueOf &value_of, const Identifier &id) {
  return value_of ? value_of(id).value : std::nullopt;
}

struct EvaluationVisitor {
  const Tree &tree;
  // The values of the preceding nodes, indexed by NodeId.
  std::span<const Result> values;
  NodeId id;
  Type default_type;
  const ValueOf &value_of;
  Operators operators;

  Result operator()(const Integer &integer) const { return literal(integer, default_type); }
  Result operator()(const Character &character) const { return literal(character, default_type); }
  Result operator()(const FoldedConstant &folded) const { return folded.value; }
  Result operator()(const Identifier &identifier) const {
    if (const auto value = value_in(value_of, identifier)) return *value;
    return fail(UnaryError::Symbol_NoValue, identifier.name);
  }
  Result operator()(const LocationCounter &counter) const {
    if (const auto value = value_in(value_of, Identifier{counter.name})) return *value;
    return fail(NullaryError::LocationCounter_NoValue);
  }
  Result operator()(const Parens &parens) const { return values[parens.inner]; }
  Result operator()(const Unary &unary) const {
    const auto &operand = values[unary.operand];
    if (!operand) return operand;
    else if (const auto ret = apply(unary.op, *operand, default_type); ret) return *ret;
    else return fail(ret.error());
  }
  Result operator()(const Binary &binary) const {
    const auto &lhs = values[binary.lhs];
    if (!lhs) return lhs;
    // Reuse the left value for a skipped right operand, which may hold an error.
    const auto &rhs = short_circuits(binary.op, lhs->bits != 0) ? lhs : values[binary.rhs];
    if (!rhs) return rhs;
    else if (const auto ret = apply(binary.op, *lhs, *rhs, default_type); !ret) return fail(ret.error());
    else if (operators == Operators::Gas && is_comparison_op(binary.op)) return make(-ret->bits, ret->type);
    else return *ret;
  }
  Result operator()(const Call &call) const {
    const auto &function = *call.function;
    if (function.category == Function::Category::NonConstExpr || !function.evaluate)
      return fail(UnaryError::Function_NotConstExpr, function.name);
    const auto arguments = arguments_of(call);
    if (!arguments) return std::unexpected(arguments.error());
    else if (const auto ret = function.evaluate(*arguments, default_type); ret) return *ret;
    else return fail(ret.error());
  }

  // Returns the call's arguments, or the first failing argument's error.
  std::expected<std::vector<Argument>, EvaluationError> arguments_of(const Call &call) const {
    const auto &function = *call.function;
    std::vector<Argument> ret;
    for (std::size_t it = 0; it < call.arguments.size(); it++) {
      const auto argument = call.arguments[it];
      const auto &value = values[argument];
      switch (function.parameters[it]) {
      case Function::Parameter::Symbol: {
        const auto *identifier = std::get_if<Identifier>(&tree[argument]);
        if (!identifier)
          return std::unexpected(EvaluationError{argument, UnaryError::Function_ExpectedSymbol, function.name});
        ret.emplace_back(value_of ? value_of(*identifier) : EvaluatedSymbol{});
        break;
      }
      case Function::Parameter::ValueIfConstant:
        ret.emplace_back(value ? std::optional<Value>(*value) : std::nullopt);
        break;
      case Function::Parameter::Value:
        if (!value) return std::unexpected(value.error());
        ret.emplace_back(*value);
        break;
      }
    }
    return ret;
  }

  template <typename... Args> Result fail(Args &&...args) const {
    return std::unexpected(EvaluationError{id, std::forward<Args>(args)...});
  }
};
} // namespace

pepp::tc::expr::Value pepp::tc::expr::literal(const Integer &integer, Type default_type) {
  // Find the smallest int type which could hold the bit pattern.
  for (u8 width = default_type.bits; width < 64; width *= 2)
    if (integer.value <= bits::mask(width / 8)) return {integer.value, {width, Bits}};
  return {integer.value, {64, Bits}};
}

pepp::tc::expr::Value pepp::tc::expr::literal(const Character &character, Type default_type) {
  return {character.value, {default_type.bits, Bits}};
}

pepp::tc::expr::Type pepp::tc::expr::result_type(UnaryOp op, Type operand, Type default_type) {
  return operation_types(op, operand, default_type).result;
}

pepp::tc::expr::Type pepp::tc::expr::result_type(BinaryOp op, Type lhs, Type rhs, Type default_type) {
  return operation_types(op, lhs, rhs, default_type).result;
}

std::expected<pepp::tc::expr::Value, pepp::tc::expr::NullaryError> pepp::tc::expr::apply(UnaryOp op, Value operand,
                                                                                          Type default_type) {
  const auto types = operation_types(op, operand.type, default_type);
  const auto v = convert(operand, types.operand);
  switch (op) {
  case UnaryOp::Plus: return v;
  case UnaryOp::Minus: return make(0 - v.bits, types.result);
  case UnaryOp::BitNot: return make(~v.bits, types.result);
  case UnaryOp::LogicalNot: return make(operand.bits == 0, types.result);
  }
  PEPP_UNREACHABLE();
}

std::expected<pepp::tc::expr::Value, pepp::tc::expr::NullaryError>
pepp::tc::expr::apply(BinaryOp op, Value lhs, Value rhs, Type default_type) {
  using enum BinaryOp;
  const auto types = operation_types(op, lhs.type, rhs.type, default_type);
  const auto l = convert(lhs, types.operand), r = convert(rhs, types.operand);
  const bool is_signed = types.operand.sign == Signed;
  const u8 width = types.operand.bits;
  switch (op) {
  case Multiply: return make(l.bits * r.bits, types.result);
  case Divide: return make((is_signed ? bits::checked_sdiv : bits::udiv)(l.bits, r.bits, width), types.result);
  case Modulo:
    if (!is_signed) return make(bits::urem(l.bits, r.bits, width), types.result);
    // srem returns 0 if the quotient overflows, but C leaves that remainder undefined.
    else if (const auto quotient = bits::checked_sdiv(l.bits, r.bits, width); !quotient)
      return make(quotient, types.result);
    else return make(bits::srem(l.bits, r.bits, width), types.result);
  case Add: return make(l.bits + r.bits, types.result);
  case Subtract: return make(l.bits - r.bits, types.result);
  // Actually need to treat shift amount as unsigned. negative shift amount is nonsense.
  case ShiftLeft: return make(bits::shl(l.bits, rhs.bits, width), types.result);
  case ShiftRight: return make((is_signed ? bits::ashr : bits::lshr)(l.bits, rhs.bits, width), types.result);
  case Less: return make(is_signed ? l.as_signed() < r.as_signed() : l.bits < r.bits, types.result);
  case LessEqual: return make(is_signed ? l.as_signed() <= r.as_signed() : l.bits <= r.bits, types.result);
  case Greater: return make(is_signed ? l.as_signed() > r.as_signed() : l.bits > r.bits, types.result);
  case GreaterEqual: return make(is_signed ? l.as_signed() >= r.as_signed() : l.bits >= r.bits, types.result);
  case Equal: return make(l.bits == r.bits, types.result);
  case NotEqual: return make(l.bits != r.bits, types.result);
  case BitAnd: return make(l.bits & r.bits, types.result);
  case BitXor: return make(l.bits ^ r.bits, types.result);
  case BitOr: return make(l.bits | r.bits, types.result);
  case LogicalAnd: return make(lhs.bits != 0 && rhs.bits != 0, types.result);
  case LogicalOr: return make(lhs.bits != 0 || rhs.bits != 0, types.result);
  }
  PEPP_UNREACHABLE();
}

std::vector<std::expected<pepp::tc::expr::Value, pepp::tc::expr::EvaluationError>>
pepp::tc::expr::node_values(const Tree &tree, Type default_type, const ValueOf &value_of, Operators operators) {
  // Nodes are in postorder, so operands are always computed first.
  std::vector<Result> values;
  values.reserve(tree.nodes().size());
  for (NodeId id = 0; id < tree.nodes().size(); id++)
    values.push_back(std::visit(EvaluationVisitor{tree, values, id, default_type, value_of, operators}, tree[id]));
  return values;
}

std::expected<pepp::tc::expr::Value, pepp::tc::expr::EvaluationError>
pepp::tc::expr::evaluate_expression(const Tree &tree, Type default_type, const ValueOf &value_of, Operators operators) {
  if (tree.empty()) return std::unexpected(EvaluationError{std::nullopt, NullaryError::Evaluation_Empty});
  return node_values(tree, default_type, value_of, operators).back();
}

std::vector<pepp::tc::expr::Type> pepp::tc::expr::node_types(const Tree &tree, Type default_type,
                                                             const TypeOf &type_of, const ValueOf &constant_of) {
  // Nodes are in postorder, so operands are always typed first.
  std::vector<Type> types(tree.nodes().size());
  const auto f = [&](const auto &n) -> Type {
    using T = std::decay_t<decltype(n)>;
    if constexpr (std::is_same_v<T, Integer> || std::is_same_v<T, Character>) return literal(n, default_type).type;
    else if constexpr (std::is_same_v<T, FoldedConstant>) return n.value.type;
    else if constexpr (std::is_same_v<T, Identifier>) {
      if (const auto value = value_in(constant_of, n)) return value->type;
      return type_of(n);
    } else if constexpr (std::is_same_v<T, LocationCounter>) return type_of(Identifier{n.name});
    else if constexpr (std::is_same_v<T, Parens>) return types[n.inner];
    else if constexpr (std::is_same_v<T, Call>) {
      std::vector<Type> arguments;
      for (const auto argument : n.arguments) arguments.push_back(types[argument]);
      return n.function->result_type(arguments, default_type);
    }
    else if constexpr (std::is_same_v<T, Unary>) return result_type(n.op, types[n.operand], default_type);
    else return result_type(n.op, types[n.lhs], types[n.rhs], default_type);
  };
  for (NodeId id = 0; id < types.size(); id++) types[id] = std::visit(f, tree[id]);
  return types;
}

pepp::tc::expr::Tree pepp::tc::expr::reassociate_constants(const Tree &tree, Type default_type, const TypeOf &type_of,
                                                           const ValueOf &constant_of, Operators operators) {
  const auto types = node_types(tree, default_type, type_of, constant_of);
  const auto values = node_values(tree, default_type, constant_of, operators);

  // Rebuild from the root, left to right so that the output stays in postorder.
  Tree ret;
  const auto rebuild = [&](const auto &self, NodeId id) -> NodeId {
    const auto copy = [&](NodeId operand) { return self(self, operand); };
    // Copy a node with no reorderable chain, or a subtree with a value, which fold_constants computes whole.
    const auto chain = values[id] ? std::nullopt : reorderable_chain(tree, id, types, values);
    if (!chain) return ret.add(map_operands(tree[id], copy));

    const auto &[op, terms] = *chain;
    std::optional<NodeId> acc;
    // An inverted first term needs a left operand, so start from the identity.
    if (terms.front().inverted) acc = ret.add(FoldedConstant{make(op->identity, types[id])});
    for (const auto &term : terms) {
      const auto operand = copy(term.id);
      acc = append_operand(ret, acc, *op, term.inverted, operand);
    }
    return *acc;
  };
  if (!tree.empty()) rebuild(rebuild, tree.root());
  return ret;
}

pepp::tc::expr::Tree pepp::tc::expr::fold_constants(const Tree &tree, Type default_type, const ValueOf &constant_of,
                                                    Operators operators) {
  const auto values = node_values(tree, default_type, constant_of, operators);

  // Rebuild from the root, replacing each subtree which has a value with a single constant.
  Tree ret;
  const auto rebuild = [&](const auto &self, NodeId id) -> NodeId {
    if (values[id]) return ret.add(constant_node(tree[id], *values[id]));
    return ret.add(map_operands(tree[id], [&](NodeId operand) { return self(self, operand); }));
  };
  if (!tree.empty()) rebuild(rebuild, tree.root());
  return ret;
}

pepp::tc::expr::Tree pepp::tc::expr::simplify(const Tree &tree, Type default_type, const TypeOf &type_of,
                                              const ValueOf &constant_of, Operators operators) {
  const auto types = node_types(tree, default_type, type_of, constant_of);
  const auto values = node_values(tree, default_type, constant_of, operators);

  Tree ret;
  const auto rebuild = [&](const auto &self, NodeId id) -> NodeId {
    const auto copy = [&](NodeId operand) { return self(self, operand); };
    // constant_node() keeps a literal as written only without Parens around it, so skip them first.
    id = skip_parens(tree, id);
    if (values[id]) return ret.add(constant_node(tree[id], *values[id]));
    const auto chain = reorderable_chain(tree, id, types, values);
    if (!chain) return ret.add(map_operands(tree[id], copy));

    std::optional<NodeId> acc;
    if (const auto constant = chain_constant(tree, *chain, types[id], default_type, values)) acc = ret.add(*constant);
    for (const auto &term : chain->terms) {
      if (values[term.id]) continue; // Part of the leading constant.
      const auto operand = copy(term.id);
      acc = append_operand(ret, acc, *chain->op, term.inverted, operand);
    }
    return *acc;
  };
  if (!tree.empty()) rebuild(rebuild, tree.root());
  return ret;
}
