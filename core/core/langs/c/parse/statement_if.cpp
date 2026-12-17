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
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/parse/statement.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// <expression> (C23 6.5.17)
// Returns the controlling expression as an rvalue. Rejects a non-scalar type (C23 6.8.4.1p1).
std::expected<Expression, ParseError> read_controlling_expression(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols) {
  if (const auto expression = read_comma_expression(tokens, ctx, symbols); !expression) return expression;
  else if (const auto value = convert_to_rvalue(*expression, ctx); !is_scalar(value.type.type))
    return std::unexpected(ParseError{ParseErrorCode::StatementRequiresScalar, expression->site});
  else return value;
}

// ['else' <secondary-block>] (C23 6.8.4)
// Returns the secondary block, stored in the long arena, or null if no 'else' comes next.
std::expected<const Statement *, ParseError> read_else_body(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols,
                                                            const FunctionScopeInfo &function) {
  // The innermost recursive call peeks first, so each 'else' binds to the nearest 'if' (C23 6.8.4.1p3).
  if (keyword_at(tokens.peek(), ctx) != Keyword::Else) return nullptr;
  tokens.advance();
  const auto block = read_secondary_block(tokens, ctx, symbols, function);
  if (!block) return std::unexpected(block.error());
  else return ctx.long_arena().make<Statement>(*block);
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
  if (!when_true) return when_true;
  const auto when_false = read_else_body(tokens, ctx, symbols, function);
  if (!when_false) return std::unexpected(when_false.error());
  const IfStatement node{*condition, ctx.long_arena().make<Statement>(*when_true), *when_false};
  return Statement{keyword, node};
}

} // namespace pepp::tc::c
