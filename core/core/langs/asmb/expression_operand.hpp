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
#pragma once
#include <expected>
#include <memory>
#include <optional>
#include "core/compile/source/location.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/asmb/instruction.hpp"
#include "core/langs/asmb/lexer.hpp"
#include "core/langs/expr/error.hpp"
#include "core/langs/expr/evaluator.hpp"
#include "core/langs/expr/parser.hpp"

namespace pepp::core::symbol {
class SymbolTable;
}

namespace pepp::tc::asmb {

// An operand parsed as an expression, but not yet given a meaning. lower() converts it to an Operand.
using ExpressionResult = std::shared_ptr<const expr::Parsed>;

// Parse and consume the expression starting the lexer's text, or return nullptr if none starts there.
std::expected<ExpressionResult, expr::Error> parse_expression(Tokens &tokens, Lexer &lexer,
                                                              const expr::Options &options,
                                                              const expr::NameLocationCounter &location_counter = {},
                                                              const expr::ValueOf &constant_of = {});

// Lower a parsed expression to the most specific Operand. Add each identifier to the symbol table. If no specific
// pattern matches, make an Expression over a copy of the tree in the arena. Return an error if a symbol-free expression
// fails to evaluate.
std::expected<Operand, expr::Error> lower(bts::ObjectArena &arena, const expr::Parsed &operand,
                                          core::symbol::SymbolTable &symtab, expr::Type default_type, u8 size);

// Decode the escape sequences of a string token into bytes in the arena. Throws std::logic_error for an invalid escape.
String string_operand(bts::ObjectArena &arena, std::string_view text,
                      bits::NumericEscapes numeric = bits::NumericEscapes::TwoHexDigits);

// True if the operand is an immediate written in decimal or hexadecimal.
inline bool is_integer(const Operand &operand) {
  const auto *immediate = std::get_if<Immediate>(&operand);
  return immediate && immediate->format != LiteralFormat::Character;
}
inline bool is_hexadecimal(const Operand &operand) {
  const auto *immediate = std::get_if<Immediate>(&operand);
  return immediate && immediate->format == LiteralFormat::Hexadecimal;
}
inline bool is_symbol(const Operand &operand) { return std::holds_alternative<SymbolReference>(operand); }

// The value of an argument which must be known as it is parsed (e.g., .EQUATE, .IF), or nullopt if it names a symbol
// which is not yet a constant, or the location counter. consteval could fail because a symbolic argument refers to a
// program location, or because the symbol has not been defined (e.g., a later equate).
std::expected<std::optional<u64>, expr::Error> equate_value(const Operand &arg, const core::symbol::SymbolTable &symtab,
                                                            support::LocationInterval location);

} // namespace pepp::tc::asmb
