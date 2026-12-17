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
#include "core/langs/asmb/codegen.hpp"
#include <algorithm>
#include <array>
#include "core/compile/ir_value/expression.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb/codegen_error.hpp"
#include "core/langs/expr/evaluator.hpp"
#include "core/langs/expr/ir.hpp"

namespace {
using pepp::tc::SymbolOffset;

namespace expr = pepp::tc::expr;

// Simplify first, so that e.g. sym - 1 + 3 becomes the constant + symbol which is easy to match against a relocation.
expr::Tree simplified(const pepp::tc::Expression &exp, const pepp::core::symbol::LeafTable &symtab) {
  return expr::simplify(*exp.tree, exp.default_type, pepp::ast::types_of(symtab, exp.default_type),
                        pepp::ast::constants_of(symtab, exp.default_type));
}

// The value an argument encodes, typed so that its sign can be checked against a constraint.
std::expected<pepp::tc::expr::Value, std::string> typed_value(const pepp::tc::Operand &operand,
                                                              const pepp::core::symbol::LeafTable &symtab) {
  using pepp::tc::expr::Value;
  using enum pepp::tc::expr::Signedness;
  if (std::holds_alternative<pepp::tc::Expression>(operand)) {
    if (auto evaluated = pepp::tc::evaluate(operand, symtab); evaluated) return *evaluated;
    else return std::unexpected(evaluated.error().message());
  } else if (const auto *immediate = std::get_if<pepp::tc::Immediate>(&operand))
    return Value{immediate->value, {64, immediate->radix == pepp::tc::Radix::SignedDecimal ? Signed : Bits}};
  else if (const auto *reference = std::get_if<pepp::tc::SymbolReference>(&operand)) {
    const auto &entry = *reference->target.symbol;
    return Value{entry.value ? entry.value->value()() : 0, {64, Bits}};
  }
  return Value{pepp::tc::value_as<u64>(operand, symtab), {64, Bits}};
}
} // namespace

bool pepp::tc::validate_argument(DiagnosticTable &diag, const LinearIR &line, const Operand &operand,
                                 const core::symbol::LeafTable &symtab, ArgumentConstraint constraint, u8 address_bits,
                                 bool narrowing_relocation) {
  using E = CodegenError;
  const auto report = [&](const E &error) {
    return diag.add_message(support::SourceLocation{line.location.file, error.loc}, error.what(), Severity::Error),
           false;
  };
  // A symbol which can move is address-sized, whatever its current value.
  if (const auto offset = symbol_offset(operand, symtab); offset && !offset->symbol->is_constant()) {
    if (narrowing_relocation || address_bits <= constraint.bits) return true;
    return report(E(E::UnaryError::Argument_AddressDoesNotFit, to_string(constraint), line.location.span));
  }
  const auto typed = typed_value(operand, symtab);
  if (!typed) return report(E(E::UnaryError::Expression_Invalid, typed.error(), line.location.span));
  return validate_value(diag, line, *typed, constraint);
}

bool pepp::tc::validate_value(DiagnosticTable &diag, const LinearIR &line, expr::Value value,
                              ArgumentConstraint constraint) {
  using E = CodegenError;
  const auto report = [&](const E &error) {
    return diag.add_message(support::SourceLocation{line.location.file, error.loc}, error.what(), Severity::Error),
           false;
  };
  if (!aligned(value, constraint)) return report(E(E::NullaryError::Argument_OddOffset, line.location.span));
  else if (!satisfies(value, constraint))
    return report(E(E::UnaryError::Argument_ValueDoesNotFit, to_string(constraint), line.location.span));
  return true;
}

bool pepp::tc::value_needs_relocation(const Operand &operand, const core::symbol::LeafTable &symtab) {
  if (const auto *reference = std::get_if<SymbolReference>(&operand)) return !reference->target.symbol->is_constant();
  // Simplification replaces constant symbols with their values, so all remaining symbols need relocation.
  else if (const auto *expression = std::get_if<Expression>(&operand))
    return !expr::is_constant_expression(simplified(*expression, symtab));
  return false;
}

bool pepp::tc::SimplifiedOperand::matches(const OperandPattern &pattern) const {
  static constexpr std::array lone_symbol{expr::Kind::Identifier};
  // If empty, then it must be a lone symbol.
  if (tree.empty()) return pattern.function.empty() && expr::matches(lone_symbol, pattern.kinds);
  else if (!expr::matches(tree.kinds(), pattern.kinds)) return false;
  // If not a function call, then matching on types of tree nodes is sufficient.
  else if (pattern.function.empty()) return true;
  // Otherwise, check that the root node contains the expected function.
  const auto *call = std::get_if<expr::Call>(&tree[tree.root()]);
  return call && call->function->name == pattern.function;
}

std::optional<pepp::tc::SimplifiedOperand> pepp::tc::simplify_operand(const Operand &operand,
                                                                      const core::symbol::LeafTable &symtab) {
  using namespace bits;
  if (const auto *reference = std::get_if<SymbolReference>(&operand))
    return SimplifiedOperand{.symbols = {reference->target.symbol}};
  const auto *expression = std::get_if<Expression>(&operand);
  if (!expression) return std::nullopt;

  SimplifiedOperand ret{.tree = simplified(*expression, symtab)};
  const auto &kinds = ret.tree.kinds();
  auto symbol = ret.symbols.begin();
  std::optional<std::size_t> constant;
  for (std::size_t it = 0; it < kinds.size(); it++) {
    if (any(kinds[it] & expr::Kind::Constant) && !constant) constant = it;
    else if (any(kinds[it] & expr::Kind::Symbolic) && symbol != ret.symbols.end()) {
      // Lowering referenced every identifier, including location counters, into the symbol table.
      const auto &node = ret.tree[static_cast<expr::NodeId>(it)];
      const auto *identifier = std::get_if<expr::Identifier>(&node);
      const auto &name = identifier ? identifier->name : std::get<expr::LocationCounter>(node).name;
      *symbol++ = symtab.get(name).value().get();
    }
  }
  // Sign extend addend so that ABS16 effectively wraps mod 2^16, which is important for expressions like `sym-2`.
  if (constant) ret.addend = expr::constant_values(ret.tree, expression->default_type)[*constant]->as_signed();
  return ret;
}

std::optional<SymbolOffset> pepp::tc::symbol_offset(const Operand &operand, const core::symbol::LeafTable &symtab) {
  const auto simplified_operand = simplify_operand(operand, symtab);
  if (simplified_operand &&
      (simplified_operand->matches(symbol_pattern) || simplified_operand->matches(constant_plus_symbol_pattern)))
    return simplified_operand->target();
  return std::nullopt;
}
