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
#include "core/compile/symbol/symbol_table.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/langs/asmb/relocatable_value.hpp"

namespace {
bool reject(pepp::tc::DiagnosticTable &diag, const pepp::tc::MachineIR &line, std::string message) {
  diag.add_message(line.location, std::move(message), pepp::tc::Severity::Error);
  return false;
}
} // namespace

bool pepp::tc::asmb::validate_value(DiagnosticTable &diag, const MachineIR &line, expr::Value value,
                                    ArgumentConstraint constraint) {
  using E = ObjectCodeError;
  if (!aligned(value, constraint)) return reject(diag, line, E::to_string(E::NullaryError::Argument_OddOffset));
  else if (!satisfies(value, constraint))
    return reject(diag, line, E::to_string(E::UnaryError::Argument_ValueDoesNotFit, to_string(constraint)));
  return true;
}

namespace {
// Returns the value of a constant or of "end - start [+ constant]" within one section, otherwise an error message.
std::expected<pepp::tc::expr::Value, std::string> size_of(const pepp::tc::SizeDirective &directive,
                                                          const pepp::core::symbol::SymbolTable &symtab) {
  using E = pepp::tc::asmb::ObjectCodeError;
  const auto name = directive.symbol->name;
  const auto &operand = directive.size;
  if (directive.symbol->is_undefined()) return std::unexpected(E::to_string(E::UnaryError::Size_UndefinedSymbol, name));

  const auto not_constant = std::unexpected(E::to_string(E::UnaryError::Size_NotConstant, name));
  const auto value = pepp::tc::asmb::evaluate_as_relocatable(operand, symtab);
  if (!value)
    return std::unexpected(pepp::tc::asmb::evaluation_error_message(operand, value.error(), not_constant.error()));
  else if (value->is_absolute()) return value->constant;
  else if (value->function || !value->sub_symbol) return not_constant;
  const auto *end = value->add_symbol, *start = value->sub_symbol;
  const auto *end_location = location_of(*end), *start_location = location_of(*start);
  if (!end_location || !start_location || end_location->section != start_location->section) return not_constant;
  const u64 difference = numeric_value(*end) - numeric_value(*start) + value->constant.as_signed();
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
