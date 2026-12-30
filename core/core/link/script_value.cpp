/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "core/link/script_value.hpp"
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/langs/expr/evaluator.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace {
namespace expr = pepp::tc::expr;
using pepp::link::ScriptContext;
using pepp::link::ScriptValue;

constexpr expr::Type script_type{64, expr::Signedness::Unsigned};

// Computes the value of one node from the values of its operands, which precede it in the tree.
struct ExpresionEvalutionVisitor {
  using enum ScriptValue::Kind;
  const ScriptContext &context;
  const expr::Tree &tree;
  // The values of the nodes before id, indexed by NodeId.
  std::span<const std::expected<ScriptValue, expr::EvaluationError>> values;
  expr::NodeId id;

  std::expected<ScriptValue, expr::EvaluationError> operator()(const expr::Integer &integer) const {
    return ScriptValue{Number, integer.value};
  }
  std::expected<ScriptValue, expr::EvaluationError> operator()(const expr::Character &character) const {
    return ScriptValue{Number, character.value};
  }
  std::expected<ScriptValue, expr::EvaluationError> operator()(const expr::FoldedConstant &folded) const {
    return ScriptValue{Number, folded.value.bits};
  }
  std::expected<ScriptValue, expr::EvaluationError> operator()(const expr::LocationCounter &) const {
    return location_counter(context);
  }
  std::expected<ScriptValue, expr::EvaluationError> operator()(const expr::Parens &parens) const {
    return values[parens.inner];
  }
  std::expected<ScriptValue, expr::EvaluationError> operator()(const expr::Identifier &identifier) const {
    if (identifier.name == "SIZEOF_HEADERS") return ScriptValue{Number, context.sizeof_headers};
    if (context.absolute_symbol)
      if (const auto value = context.absolute_symbol(identifier.name)) return ScriptValue{Absolute, *value};
    return std::unexpected(expr::EvaluationError(id, expr::UnaryError::Symbol_NoValue, identifier.name));
  }
  std::expected<ScriptValue, expr::EvaluationError> operator()(const expr::Unary &unary) const {
    auto operand = values[unary.operand];
    if (!operand) return operand;
    const auto result = expr::apply(unary.op, {operand->value, script_type}, script_type);
    if (!result) return std::unexpected(expr::EvaluationError(id, result.error()));
    operand->value = result->bits;
    return operand;
  }
  std::expected<ScriptValue, expr::EvaluationError> operator()(const expr::Binary &binary) const {
    const auto &lhs = values[binary.lhs], &rhs = values[binary.rhs];
    if (!lhs) return lhs;
    else if (!rhs) return rhs;
    const auto value = combine(binary.op, *lhs, *rhs, context);
    if (!value) return std::unexpected(expr::EvaluationError(id, value.error()));
    return *value;
  }
  // Defined out-of-line to allow for more efficient dispatch to function calls by name.
  std::expected<ScriptValue, expr::EvaluationError> operator()(const expr::Call &call) const;

  // ALIGN(exp, align) aligns the expression to a given alignment.
  // ALIGN(align) returns the the location counter aligned to align without modifying the location counter.
  // It is equivalent to ALIGN(ABSOLUTE(.), align)).
  std::expected<ScriptValue, expr::EvaluationError> call_align(const expr::Call &call) const {
    const auto &alignment = values[call.arguments.back()];
    if (!alignment) return alignment;
    std::expected<ScriptValue, expr::EvaluationError> aligned = location_counter(context);
    if (call.arguments.size() == 2) aligned = values[call.arguments.front()];
    if (!aligned) return aligned;
    // A relative value is an offset, so align the address of the section plus the offset.
    const u64 base = aligned->kind == Relative ? context.memory_of(aligned->section).address : 0;
    aligned->value = bits::round_up(base + aligned->value, alignment->value) - base;
    return aligned;
  }
  // ADDR(section) may only reference already-placed sections.
  std::expected<ScriptValue, expr::EvaluationError> call_addr(const expr::Call &call) const {
    using enum expr::UnaryError;
    if (const auto section = section_argument(call); !section) return std::unexpected(section.error());
    else if (!*section || !context.memory_of(*section).placed) {
      const auto &identifier = std::get<expr::Identifier>(tree[call.arguments.front()]);
      return std::unexpected(expr::EvaluationError(id, Symbol_InvalidForwardReference, identifier.name));
    } else return ScriptValue{Absolute, context.memory_of(*section).address};
  }
  // SIZEOF of a missing section is 0, which is consistent with ld.
  std::expected<ScriptValue, expr::EvaluationError> call_sizeof(const expr::Call &call) const {
    if (const auto section = section_argument(call); !section) return std::unexpected(section.error());
    else return ScriptValue{Number, *section ? context.memory_of(*section).size : 0};
  }
  std::expected<ScriptValue, expr::EvaluationError> call_constant(const expr::Call &call) const {
    const auto name = symbol_argument(call);
    if (!name) return std::unexpected(name.error());
    else if (*name == "MAXPAGESIZE") return ScriptValue{Number, context.max_page_size};
    return std::unexpected(expr::EvaluationError(id, expr::UnaryError::Constant_Unknown, *name));
  }
  // Returns the output section identified by the first argument, or a falsey ID if the script has no such section.
  std::expected<pepp::link::OutputSectionID, expr::EvaluationError> section_argument(const expr::Call &call) const {
    return symbol_argument(call).transform(context.find_section);
  }
  // Returns the first argument, which must be an identifier.
  std::expected<std::string_view, expr::EvaluationError> symbol_argument(const expr::Call &call) const {
    const auto argument = call.arguments.front();
    if (const auto *identifier = std::get_if<expr::Identifier>(&tree[argument])) return identifier->name;
    return std::unexpected(
        expr::EvaluationError(argument, expr::UnaryError::Function_ExpectedSymbol, call.function->name));
  }
};

using CallHandler =
    std::expected<ScriptValue, expr::EvaluationError> (ExpresionEvalutionVisitor::*)(const expr::Call &) const;

const std::unordered_map<std::string_view, CallHandler> call_handlers{
    {"ADDR", &ExpresionEvalutionVisitor::call_addr},
    {"ALIGN", &ExpresionEvalutionVisitor::call_align},
    {"CONSTANT", &ExpresionEvalutionVisitor::call_constant},
    {"SIZEOF", &ExpresionEvalutionVisitor::call_sizeof},
};

std::expected<ScriptValue, expr::EvaluationError> ExpresionEvalutionVisitor::operator()(const expr::Call &call) const {
  const auto name = call.function->name;
  const auto handler = call_handlers.find(name);
  if (handler == call_handlers.end())
    return std::unexpected(expr::EvaluationError(id, expr::UnaryError::Function_Unknown, name));
  return (this->*handler->second)(call);
}
} // namespace

pepp::link::ScriptValue pepp::link::location_counter(const ScriptContext &context) {
  if (!context.current) return {ScriptValue::Kind::Absolute, context.dot};
  return {ScriptValue::Kind::Relative, context.dot - context.memory_of(context.current).address, context.current};
}

u64 pepp::link::absolute(const ScriptValue &value, const ScriptContext &context) {
  if (value.kind != ScriptValue::Kind::Relative) return value.value;
  return context.memory_of(value.section).address + value.value;
}

std::expected<pepp::link::ScriptValue, pepp::tc::expr::NullaryError>
pepp::link::combine(tc::expr::BinaryOp op, ScriptValue lhs, ScriptValue rhs, const ScriptContext &context) {
  using enum ScriptValue::Kind;
  const auto apply = [&](u64 l, u64 r) -> std::expected<u64, expr::NullaryError> {
    const auto result = expr::apply(op, {l, script_type}, {r, script_type}, script_type);
    if (!result) return std::unexpected(result.error());
    return result->bits;
  };
  // Comparisons and logical operators produce numbers.
  const bool number_result =
      op == expr::BinaryOp::LogicalAnd || op == expr::BinaryOp::LogicalOr || expr::is_comparison_op(op);
  // Arithmetic on an offset and a number gives an offset. On two offsets within a section, it gives a number inside an
  // output section description, and an absolute value elsewhere.
  if (lhs.kind == Relative && (rhs.kind == Number || (rhs.kind == Relative && rhs.section == lhs.section))) {
    if (const auto value = apply(lhs.value, rhs.value); !value) return std::unexpected(value.error());
    else if (number_result || rhs.kind == Relative) return ScriptValue{context.current ? Number : Absolute, *value};
    else return ScriptValue{Relative, *value, lhs.section};
  } else if (lhs.kind == Number && rhs.kind == Relative) {
    if (const auto value = apply(lhs.value, rhs.value); !value) return std::unexpected(value.error());
    else if (number_result) return ScriptValue{Number, *value};
    else return ScriptValue{Relative, *value, rhs.section};
  }
  // Otherwise, operate on absolute addresses.

  if (const auto value = apply(absolute(lhs, context), absolute(rhs, context)); !value)
    return std::unexpected(value.error());
  else if (number_result || (lhs.kind == Number && rhs.kind == Number)) return ScriptValue{Number, *value};
  // An operation between two addresses is a number.
  else if (lhs.kind != Number && rhs.kind != Number && context.current) return ScriptValue{Number, *value};
  else return ScriptValue{Absolute, *value};
}

std::expected<pepp::link::ScriptValue, pepp::tc::expr::EvaluationError>
pepp::link::evaluate(const tc::expr::Tree &tree, const ScriptContext &context) {
  if (tree.empty()) return std::unexpected(expr::EvaluationError(std::nullopt, expr::NullaryError::Evaluation_Empty));
  // Nodes are in postorder, so each node's operands are evaluated before it.
  std::vector<std::expected<ScriptValue, expr::EvaluationError>> values;
  values.reserve(tree.nodes().size());
  for (expr::NodeId id = 0; id < tree.nodes().size(); ++id)
    values.push_back(std::visit(ExpresionEvalutionVisitor{context, tree, values, id}, tree[id]));
  return values.back();
}
