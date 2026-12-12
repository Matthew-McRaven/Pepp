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
#include "core/compile/ir_value/base.hpp"
#include "core/compile/source/location.hpp"
#include "core/langs/asmb/asmb_lexer.hpp"
#include "core/langs/expr/error.hpp"
#include "core/langs/expr/evaluator.hpp"
#include "core/langs/expr/parser.hpp"

namespace pepp::core::symbol {
class LeafTable;
}

// Expression operands for the assemblers, which share expression syntax but not their parsers.
namespace pepp::tc::parser {

// An operand parsed as an expression, but not yet given a meaning. lower() converts it to an IRValue for use in the
// assembler.
using ExpressionResult = std::shared_ptr<const expr::Parsed>;

// Parse an expression from lexer's text, which must start at cursor's next token. Returns nullptr if none starts there,
// otherwise consumes one token standing in for the expression's text. If a rollback replays that token, returns the
// same expression, even if the remaining arguments differ. Returns an error if cursor holds other lookahead, since
// lexer's text is past it. The remaining arguments are as for expr::parse.
std::expected<ExpressionResult, expr::Error> parse_expression(lex::AsmbCursor &cursor, lex::AsmbLexer &lexer,
                                                              const expr::Options &options,
                                                              const expr::NameLocationCounter &location_counter = {},
                                                              const expr::ValueOf &constant_of = {});

// Convert a parsed expression to an IRValue, prefering the most specfic IRValue possible. Only if no specific pattern
// matches is an Expression IRValue created. Identifiers are referenced into the symbol table at this time. Symbol-free
// expressions that fail to evaluate raise an error at this time.
std::expected<std::shared_ptr<ast::IRValue>, expr::Error> lower(const expr::Parsed &operand,
                                                                std::shared_ptr<core::symbol::LeafTable> symtab,
                                                                expr::Type default_type, u8 size);

// The value of an argument which must be known as it is parsed (e.g., .EQUATE, .IF), or nullopt if it names a symbol
// which is not yet a constant, or the location counter. consteval could fail because a symbolic argument refers to a
// program location, or because the symbol has not been defined (e.g., a later equate).
std::expected<std::optional<u64>, expr::Error> equate_value(ast::IRValue &arg, support::LocationInterval location);

} // namespace pepp::tc::parser
