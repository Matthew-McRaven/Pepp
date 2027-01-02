/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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
#include "core/langs/asmb/relocatable_value.hpp"
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/langs/expr/evaluator.hpp"
#include "core/langs/expr/tree.hpp"

namespace {

namespace asmb = pepp::tc::asmb;
namespace expr = pepp::tc::expr;
using pepp::core::symbol::SymbolTable;
using NodeValue = std::expected<expr::Value, expr::EvaluationError>;

// An expression without the relocation function around it.
struct SplitRoot {
  expr::NodeId id;
  const expr::Function *function = nullptr;
};

// Returns the node inside any parentheses.
expr::NodeId skip_parens(const expr::Tree &tree, expr::NodeId id) {
  while (const auto *parens = std::get_if<expr::Parens>(&tree[id])) id = parens->inner;
  return id;
}

// Splits a one-argument call at the root into its argument and function. Returns other roots without a function.
SplitRoot split_root_call(const expr::Tree &tree) {
  const auto id = skip_parens(tree, tree.root());
  const auto *call = std::get_if<expr::Call>(&tree[id]);
  if (call && call->arguments.size() == 1) return {call->arguments.front(), call->function};
  return {id};
}

// Returns a symbol plus a zero constant of the given width.
asmb::RelocatableValue symbol_term(const SymbolTable &symtab, std::string_view name, u8 width) {
  const auto *entry = symtab.get(name);
  if (!entry) throw std::logic_error("evaluate_as_relocatable: the symbol table lacks a symbol of the expression");
  return {.add_symbol = entry, .constant = {0, {width, expr::Signedness::Bits}}};
}

// Returns the sum or difference of two values, or nullopt if two symbols would have the same sign.
std::optional<asmb::RelocatableValue> combine(expr::BinaryOp op, asmb::RelocatableValue lhs, asmb::RelocatableValue rhs,
                                              expr::Type default_type) {
  if (op == expr::BinaryOp::Subtract) std::swap(rhs.add_symbol, rhs.sub_symbol);
  if ((lhs.add_symbol && rhs.add_symbol) || (lhs.sub_symbol && rhs.sub_symbol)) return std::nullopt;
  return asmb::RelocatableValue{.add_symbol = lhs.add_symbol ? lhs.add_symbol : rhs.add_symbol,
                                .sub_symbol = lhs.sub_symbol ? lhs.sub_symbol : rhs.sub_symbol,
                                .constant = expr::apply(op, lhs.constant, rhs.constant, default_type).value()};
}

// Returns a subtree's value if it only adds and subtracts symbols and constants within the default width.
std::optional<asmb::RelocatableValue> collect_terms(const asmb::Expression &expression,
                                                    std::span<const NodeValue> values, expr::NodeId id,
                                                    const SymbolTable &symtab) {
  const u8 width = expression.default_type.bits;
  if (const auto &value = values[id]) {
    if (value->type.bits > width) return std::nullopt;
    return asmb::RelocatableValue{.constant = *value};
  }
  const expr::Node &node = (*expression.tree)[id];
  if (const auto *parens = std::get_if<expr::Parens>(&node))
    return collect_terms(expression, values, parens->inner, symtab);
  else if (const auto *identifier = std::get_if<expr::Identifier>(&node))
    return symbol_term(symtab, identifier->name, width);
  else if (const auto *counter = std::get_if<expr::LocationCounter>(&node))
    return symbol_term(symtab, counter->name, width);
  else if (const auto *binary = std::get_if<expr::Binary>(&node);
           binary && (binary->op == expr::BinaryOp::Add || binary->op == expr::BinaryOp::Subtract)) {
    const auto lhs = collect_terms(expression, values, binary->lhs, symtab);
    const auto rhs = collect_terms(expression, values, binary->rhs, symtab);
    if (lhs && rhs) return combine(binary->op, *lhs, *rhs, expression.default_type);
  }
  return std::nullopt;
}

// Returns an expression as a relocatable value, or the error of its root node.
std::expected<asmb::RelocatableValue, expr::EvaluationError>
evaluate_expression_as_relocatable(const asmb::Expression &expression, const SymbolTable &symtab) {
  const expr::Tree &tree = *expression.tree;
  if (tree.empty()) return std::unexpected(expr::EvaluationError{std::nullopt, expr::NullaryError::Evaluation_Empty});
  const auto values = expr::node_values(tree, expression.default_type,
                                        asmb::constants_of(symtab, expression.default_type), expression.operators);

  if (const auto &value = values.back())
    return asmb::RelocatableValue{.constant = asmb::with_default_sign(*value, expression.default_type)};
  const auto root = split_root_call(tree);
  auto terms = collect_terms(expression, values, root.id, symtab);
  if (!terms || !terms->add_symbol) return std::unexpected(values.back().error());
  terms->function = root.function;
  return *terms;
}

} // namespace

std::optional<pepp::tc::asmb::OperandForm> pepp::tc::asmb::RelocatableValue::form() const {
  if (!add_symbol) return std::nullopt;
  else if (!sub_symbol) return OperandForm::Symbol;
  else if (core::symbol::is_location_counter(*sub_symbol)) return OperandForm::SymbolMinusCounter;
  return OperandForm::SymbolMinusSymbol;
}

std::expected<pepp::tc::asmb::RelocatableValue, pepp::tc::expr::EvaluationError>
pepp::tc::asmb::evaluate_as_relocatable(const Operand &operand, const core::symbol::SymbolTable &symtab) {
  if (const auto *expression = std::get_if<Expression>(&operand))
    return evaluate_expression_as_relocatable(*expression, symtab);
  else if (const auto *reference = std::get_if<SymbolReference>(&operand)) {
    const auto &[symbol, addend] = reference->target;
    if (!symbol->is_constant())
      return RelocatableValue{.add_symbol = symbol,
                              .constant = {static_cast<u64>(addend), {64, expr::Signedness::Signed}}};
    const auto value = evaluate(operand, symtab);
    if (!value) return std::unexpected(value.error());
    return RelocatableValue{.constant = *value};
  } else if (const auto *immediate = std::get_if<Immediate>(&operand)) {
    // Keep every bit, since the range check must reject those above the size.
    const bool is_signed = immediate->format == LiteralFormat::SignedDecimal;
    const auto sign = is_signed ? expr::Signedness::Signed : expr::Signedness::Bits;
    return RelocatableValue{.constant = {immediate->value, {64, sign}}};
  }
  return RelocatableValue{.constant = {value_as<u64>(operand, symtab), {64, expr::Signedness::Bits}}};
}

std::string pepp::tc::asmb::evaluation_error_message(const Operand &operand, const expr::EvaluationError &error,
                                                     std::string unrelocatable) {
  using namespace bits;
  const auto *expression = std::get_if<Expression>(&operand);
  if (expression && error.node &&
      any(expression->tree->kinds()[*error.node] & (expr::Kind::Symbolic | expr::Kind::Call)))
    return unrelocatable;
  return ObjectCodeError::to_string(ObjectCodeError::UnaryError::Expression_Invalid, error.message());
}

std::optional<pepp::tc::asmb::SymbolOffset> pepp::tc::asmb::symbol_offset(const Operand &operand,
                                                                          const core::symbol::SymbolTable &symtab) {
  const auto value = evaluate_as_relocatable(operand, symtab);
  if (!value || value->function || value->form() != OperandForm::Symbol) return std::nullopt;
  return value->target();
}
