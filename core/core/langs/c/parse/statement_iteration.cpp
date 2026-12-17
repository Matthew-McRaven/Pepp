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
#include "core/langs/c/parse/statement_iteration.hpp"
#include "core/langs/c/parse/statement.hpp"

namespace pepp::tc::c {

namespace {

// <secondary-block> (C23 6.8.5)
// Returns the loop body, in which 'break' and 'continue' may appear (C23 6.8.6.2p1, 6.8.6.3p1).
std::expected<const Statement *, ParseError> read_loop_body(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols, FunctionScopeInfo function) {
  function.break_scope = function.continue_scope = true;
  return read_secondary_block(tokens, ctx, symbols, function);
}

// 'while' '(' <expression> ')' ';' (C23 6.8.5)
// Returns the controlling expression of a 'do' statement.
std::expected<Expression, ParseError> read_do_condition(ParserTokens &tokens, CompileContext &ctx,
                                                        ScopedSymbolTable &symbols) {
  if (keyword_at(tokens.peek(), ctx) != Keyword::While)
    return std::unexpected(missing_syntax(ParseErrorCode::ExpectedWhile, tokens));
  tokens.advance();
  const auto condition = read_parenthesized(tokens, [&] { return read_controlling_expression(tokens, ctx, symbols); });
  if (!condition) return condition;
  else if (const auto closed = read_punct(tokens, Punct::Semi); !closed) return std::unexpected(closed.error());
  else return condition;
}

} // namespace

std::expected<Statement, ParseError> read_while_statement(ParserTokens &tokens, CompileContext &ctx,
                                                          ScopedSymbolTable &symbols,
                                                          const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  // Tags and enumeration constants declared in the condition end with the loop, a block (C23 6.8p1, p3).
  const ParseScope scope(symbols);
  const auto condition = read_parenthesized(tokens, [&] { return read_controlling_expression(tokens, ctx, symbols); });
  if (!condition) return std::unexpected(condition.error());
  const auto body = read_loop_body(tokens, ctx, symbols, function);
  if (!body) return std::unexpected(body.error());
  return Statement{keyword, WhileStatement{*condition, *body}};
}

std::expected<Statement, ParseError> read_do_statement(ParserTokens &tokens, CompileContext &ctx,
                                                       ScopedSymbolTable &symbols, const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  // Tags and enumeration constants declared in the condition end with the loop, a block (C23 6.8p1, p3).
  const ParseScope scope(symbols);
  const auto body = read_loop_body(tokens, ctx, symbols, function);
  if (!body) return std::unexpected(body.error());
  const auto condition = read_do_condition(tokens, ctx, symbols);
  if (!condition) return std::unexpected(condition.error());
  return Statement{keyword, DoStatement{*body, *condition}};
}

} // namespace pepp::tc::c
