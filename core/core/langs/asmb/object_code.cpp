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
#include "core/langs/asmb/object_code.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#include "core/compile/symbol/symbol_table.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/langs/expr/evaluator.hpp"
#include "core/langs/expr/ir.hpp"

namespace {
using pepp::tc::asmb::SymbolOffset;

namespace expr = pepp::tc::expr;

// Simplify first, so that e.g. sym - 1 + 3 becomes the constant + symbol which is easy to match against a relocation.
expr::Tree simplified(const pepp::tc::asmb::Expression &exp, const pepp::core::symbol::SymbolTable &symtab) {
  return expr::simplify(*exp.tree, exp.default_type, pepp::tc::asmb::types_of(symtab, exp.default_type),
                        pepp::tc::asmb::constants_of(symtab, exp.default_type));
}

// The value an argument encodes, typed so that its sign can be checked against a constraint.
std::expected<pepp::tc::expr::Value, std::string> typed_value(const pepp::tc::asmb::Operand &operand,
                                                              const pepp::core::symbol::SymbolTable &symtab) {
  using pepp::tc::expr::Value;
  using enum pepp::tc::expr::Signedness;
  if (std::holds_alternative<pepp::tc::asmb::Expression>(operand)) {
    if (auto evaluated = pepp::tc::asmb::evaluate(operand, symtab); evaluated) return *evaluated;
    else return std::unexpected(evaluated.error().message());
  } else if (const auto *immediate = std::get_if<pepp::tc::asmb::Immediate>(&operand))
    return Value{immediate->value,
                 {64, immediate->format == pepp::tc::asmb::LiteralFormat::SignedDecimal ? Signed : Bits}};
  else if (const auto *reference = std::get_if<pepp::tc::asmb::SymbolReference>(&operand))
    return Value{numeric_value(*reference->target.symbol), {64, Bits}};
  return Value{pepp::tc::asmb::value_as<u64>(operand, symtab), {64, Bits}};
}

bool reject(pepp::tc::DiagnosticTable &diag, const pepp::tc::MachineIR &line, std::string message) {
  diag.add_message(line.location, std::move(message), pepp::tc::Severity::Error);
  return false;
}
} // namespace

bool pepp::tc::asmb::validate_argument(DiagnosticTable &diag, const MachineIR &line, const Operand &operand,
                                       const core::symbol::SymbolTable &symtab, ArgumentConstraint constraint,
                                       u8 address_bits, bool narrowing_relocation) {
  using E = ObjectCodeError;
  // A symbol which can move is address-sized, whatever its current value.
  if (const auto offset = symbol_offset(operand, symtab); offset && !offset->symbol->is_constant()) {
    if (narrowing_relocation || address_bits <= constraint.bits) return true;
    return reject(diag, line, E::to_string(E::UnaryError::Argument_AddressDoesNotFit, to_string(constraint)));
  }
  const auto typed = typed_value(operand, symtab);
  if (!typed) return reject(diag, line, E::to_string(E::UnaryError::Expression_Invalid, typed.error()));
  return validate_value(diag, line, *typed, constraint);
}

bool pepp::tc::asmb::validate_value(DiagnosticTable &diag, const MachineIR &line, expr::Value value,
                                    ArgumentConstraint constraint) {
  using E = ObjectCodeError;
  if (!aligned(value, constraint)) return reject(diag, line, E::to_string(E::NullaryError::Argument_OddOffset));
  else if (!satisfies(value, constraint))
    return reject(diag, line, E::to_string(E::UnaryError::Argument_ValueDoesNotFit, to_string(constraint)));
  return true;
}

bool pepp::tc::asmb::value_needs_relocation(const Operand &operand, const core::symbol::SymbolTable &symtab) {
  if (const auto *reference = std::get_if<SymbolReference>(&operand)) return !reference->target.symbol->is_constant();
  // Simplification replaces constant symbols with their values, so all remaining symbols need relocation.
  else if (const auto *expression = std::get_if<Expression>(&operand))
    return !expr::is_constant_expression(simplified(*expression, symtab));
  return false;
}

namespace {
using pepp::tc::expr::Kind;
constexpr std::array difference_kinds{Kind::Symbolic, Kind::Symbolic, Kind::Subtract};
constexpr std::array constant_plus_difference_kinds{Kind::Constant, Kind::Symbolic, Kind::Add, Kind::Symbolic,
                                                    Kind::Subtract};
constexpr pepp::tc::asmb::OperandPattern difference_pattern{.kinds = difference_kinds};
constexpr pepp::tc::asmb::OperandPattern constant_plus_difference_pattern{.kinds = constant_plus_difference_kinds};

// Returns the value of a constant or of "end - start [+ constant]" within one section, otherwise an error message.
std::expected<pepp::tc::expr::Value, std::string> size_of(const pepp::tc::SizeDirective &directive,
                                                          const pepp::core::symbol::SymbolTable &symtab) {
  using E = pepp::tc::asmb::ObjectCodeError;
  const auto name = directive.symbol->name;
  const auto &operand = directive.size.operand;
  if (directive.symbol->is_undefined()) return std::unexpected(E::to_string(E::UnaryError::Size_UndefinedSymbol, name));
  else if (!pepp::tc::asmb::value_needs_relocation(operand, symtab))
    return typed_value(operand, symtab).transform_error([](const std::string &message) {
      return E::to_string(E::UnaryError::Expression_Invalid, message);
    });

  const auto not_constant = std::unexpected(E::to_string(E::UnaryError::Size_NotConstant, name));
  const auto simplified = pepp::tc::asmb::simplify_operand(operand, symtab);
  if (!simplified->matches(difference_pattern) && !simplified->matches(constant_plus_difference_pattern))
    return not_constant;
  const auto &[end, start] = simplified->symbols;
  const auto *end_location = location_of(*end), *start_location = location_of(*start);
  if (!end_location || !start_location || end_location->section != start_location->section) return not_constant;
  const u64 difference = numeric_value(*end) - numeric_value(*start) + simplified->addend;
  return pepp::tc::expr::Value{difference, {64, pepp::tc::expr::Signedness::Signed}};
}
} // namespace

void pepp::tc::asmb::assign_symbol_sizes(DiagnosticTable &diag, std::span<MachineIR *const> lines,
                                         const core::symbol::SymbolTable &symtab) {
  // The width of st_size in a 32-bit ELF file.
  static constexpr ArgumentConstraint st_size_constraint{32, expr::Signedness::Unsigned};
  for (const auto *line : lines) {
    if (line->type() != SizeDirective::TYPE) continue;
    const auto &directive = static_cast<const SizeDirective &>(*line);
    const auto size = size_of(directive, symtab);
    if (!size) reject(diag, *line, size.error());
    else if (validate_value(diag, *line, *size, st_size_constraint)) directive.symbol->declared_size = size->bits;
  }
}

bool pepp::tc::asmb::SimplifiedOperand::matches(const OperandPattern &pattern) const {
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

std::optional<pepp::tc::asmb::SimplifiedOperand>
pepp::tc::asmb::simplify_operand(const Operand &operand, const core::symbol::SymbolTable &symtab) {
  using namespace bits;
  if (const auto *reference = std::get_if<SymbolReference>(&operand))
    return SimplifiedOperand{.symbols = {reference->target.symbol}, .addend = reference->target.addend};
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
      const auto *entry = symtab.get(name);
      if (!entry) throw std::logic_error("simplify_operand: an identifier of the operand has no symbol");
      *symbol++ = entry;
    }
  }
  // Sign extend addend so that ABS16 effectively wraps mod 2^16, which is important for expressions like `sym-2`.
  if (constant) ret.addend = expr::constant_values(ret.tree, expression->default_type)[*constant]->as_signed();
  return ret;
}

std::optional<SymbolOffset> pepp::tc::asmb::symbol_offset(const Operand &operand,
                                                          const core::symbol::SymbolTable &symtab) {
  const auto simplified_operand = simplify_operand(operand, symtab);
  if (simplified_operand &&
      (simplified_operand->matches(symbol_pattern) || simplified_operand->matches(constant_plus_symbol_pattern)))
    return simplified_operand->target();
  return std::nullopt;
}
