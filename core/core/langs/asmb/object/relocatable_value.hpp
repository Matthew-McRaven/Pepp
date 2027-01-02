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
#pragma once
#include <expected>
#include <optional>
#include <string>
#include "core/compile/ir_machine/operand.hpp"
#include "core/integers.h"
#include "core/langs/expr/error.hpp"
#include "core/langs/expr/value.hpp"

namespace pepp::core::symbol {
class Entry;
class SymbolTable;
} // namespace pepp::core::symbol

namespace pepp::tc::expr {
struct Function;
} // namespace pepp::tc::expr

namespace pepp::tc::asmb {

enum class OperandForm : u8 { Symbol, SymbolMinusSymbol, SymbolMinusCounter };

// The value `add_symbol - sub_symbol + constant`, under an optional relocation function.
struct RelocatableValue {
  const core::symbol::Entry *add_symbol = nullptr;
  // evaluate_as_relocatable() never returns a subtracted symbol without an added one.
  const core::symbol::Entry *sub_symbol = nullptr;
  expr::Value constant;
  const expr::Function *function = nullptr;

  bool is_absolute() const { return !add_symbol && !sub_symbol; }
  // Returns nullopt for an absolute value.
  std::optional<OperandForm> form() const;
  SymbolOffset target() const { return {add_symbol, constant.as_signed()}; }
};

// Returns the operand's RelocatableValue. If it has none, returns the error from evaluating the whole operand.
std::expected<RelocatableValue, expr::EvaluationError> evaluate_as_relocatable(const Operand &operand,
                                                                               const core::symbol::SymbolTable &symtab);
// Returns the text if evaluation failed at a symbol, `.` or a call, else the message for an invalid expression.
std::string evaluation_error_message(const Operand &operand, const expr::EvaluationError &error,
                                     std::string unrelocatable);
// Returns the target of a symbol [+ constant] operand with no relocation function, unless the symbol is a constant.
std::optional<SymbolOffset> symbol_offset(const Operand &operand, const core::symbol::SymbolTable &symtab);

} // namespace pepp::tc::asmb
