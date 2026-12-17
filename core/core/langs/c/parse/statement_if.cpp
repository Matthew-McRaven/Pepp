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
#include "core/langs/c/parse/statement_if.hpp"
#include "core/langs/c/parse/statement.hpp"

namespace pepp::tc::c {

namespace {

// ['else' <secondary-block>] (C23 6.8.4)
// Returns the secondary block, or null if no 'else' comes next.
std::expected<const Statement *, ParseError> read_else_body(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols,
                                                            const FunctionScopeInfo &function) {
  // The innermost recursive call peeks first, so each 'else' binds to the nearest 'if' (C23 6.8.4.1p3).
  if (keyword_at(tokens.peek(), ctx) != Keyword::Else) return nullptr;
  tokens.advance();
  return read_secondary_block(tokens, ctx, symbols, function);
}

} // namespace

std::expected<Statement, ParseError> read_if_statement(ParserTokens &tokens, CompileContext &ctx,
                                                       ScopedSymbolTable &symbols, const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  // Tags and enumeration constants declared in the condition end with the if statement, a block (C23 6.8p1, p3).
  const ParseScope scope(symbols);
  const auto condition = read_parenthesized(tokens, [&] { return read_controlling_expression(tokens, ctx, symbols); });
  if (!condition) return std::unexpected(condition.error());
  const auto when_true = read_secondary_block(tokens, ctx, symbols, function);
  if (!when_true) return std::unexpected(when_true.error());
  const auto when_false = read_else_body(tokens, ctx, symbols, function);
  if (!when_false) return std::unexpected(when_false.error());
  const IfStatement node{*condition, *when_true, *when_false};
  return Statement{keyword, node};
}

} // namespace pepp::tc::c
