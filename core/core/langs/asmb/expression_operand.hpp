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
#include <vector>
#include "core/compile/ir_value/base.hpp"
#include "core/compile/source/location.hpp"
#include "core/ds/alloc/object_arena.hpp"
#include "core/langs/asmb/asmb_lexer.hpp"
#include "core/langs/asmb/instruction.hpp"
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

// The expressions read by one statement, indexed by the value of an ExpressionPlaceholder token.
using ExpressionCache = std::vector<ExpressionResult>;

// Drops the expressions cached since construction, which frees a statement's expressions and keeps an enclosing
// statement's (e.g., around a macro expansion).
class ExpressionScope {
public:
  explicit ExpressionScope(ExpressionCache &cache) : _cache(cache), _mark(cache.size()) {}
  ~ExpressionScope() { _cache.erase(_cache.begin() + _mark, _cache.end()); }
  ExpressionScope(const ExpressionScope &) = delete;
  ExpressionScope &operator=(const ExpressionScope &) = delete;

private:
  ExpressionCache &_cache;
  std::size_t _mark;
};

// Parse an expression from lexer's text, which must start at cursor's next token. Returns nullptr if none starts there.
// Otherwise consumes an ExpressionPlaceholder token to force &lexer to skip over the text lexer by child parser, and
// stores the expression in the cache. If a rollback replays that token, return the same expression. Errors if cursor
// holds a lookahead other than the placeholder. Remaining args passed to expression parser.
std::expected<ExpressionResult, expr::Error> parse_expression(lex::AsmbCursor &cursor, lex::AsmbLexer &lexer,
                                                              ExpressionCache &cache, const expr::Options &options,
                                                              const expr::NameLocationCounter &location_counter = {},
                                                              const expr::ValueOf &constant_of = {});

// Same rules as the Operand overload below. Needed only while RISC-V instruction immediates hold an IRValue.
std::expected<std::shared_ptr<ast::IRValue>, expr::Error> lower(const expr::Parsed &operand,
                                                                std::shared_ptr<core::symbol::LeafTable> symtab,
                                                                expr::Type default_type, u8 size);

// Lower a parsed expression to the most specific Operand. Add each identifier to the symbol table. If no specific
// pattern matches, make an Expression over a copy of the tree in the arena. Return an error if a symbol-free expression
// fails to evaluate.
std::expected<Operand, expr::Error> lower(bts::ObjectArena &arena, const expr::Parsed &operand,
                                          core::symbol::LeafTable &symtab, expr::Type default_type, u8 size);

// Decode the escape sequences of a string token into bytes in the arena. Throws std::logic_error for an invalid escape.
String string_operand(bts::ObjectArena &arena, std::string_view text);

// True if the operand is an immediate written in decimal or hexadecimal.
inline bool is_integer(const Operand &operand) {
  const auto *immediate = std::get_if<Immediate>(&operand);
  return immediate && immediate->radix != Radix::Character;
}
inline bool is_hexadecimal(const Operand &operand) {
  const auto *immediate = std::get_if<Immediate>(&operand);
  return immediate && immediate->radix == Radix::Hexadecimal;
}
inline bool is_symbol(const Operand &operand) { return std::holds_alternative<SymbolReference>(operand); }

// The value of an argument which must be known as it is parsed (e.g., .EQUATE, .IF), or nullopt if it names a symbol
// which is not yet a constant, or the location counter. consteval could fail because a symbolic argument refers to a
// program location, or because the symbol has not been defined (e.g., a later equate).
std::expected<std::optional<u64>, expr::Error> equate_value(const Operand &arg, const core::symbol::LeafTable &symtab,
                                                            support::LocationInterval location);

} // namespace pepp::tc::parser
