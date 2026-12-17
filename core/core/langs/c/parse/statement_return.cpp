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
#include "core/langs/c/parse/statement_return.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_comma.hpp"

namespace pepp::tc::c {

namespace {

// Returns the expression converted to the result type, or nullopt for 'return;'. A void function accepts only
// 'return;', and any other function requires an expression (C23 6.8.6.4p1).
std::expected<std::optional<Expression>, ParseError> read_return_value(ParserTokens &tokens, CompileContext &ctx,
                                                                       ScopedSymbolTable &symbols, const Token &keyword,
                                                                       TypeRef result) {
  if (next_is(tokens, Punct::Semi)) {
    if (is_void(result)) return std::nullopt;
    else return std::unexpected(ParseError{ParseErrorCode::ReturnMissingExpression, keyword});
  } else if (const auto value = read_comma_expression(tokens, ctx, symbols); !value)
    return std::unexpected(value.error());
  else if (is_void(result)) return std::unexpected(ParseError{ParseErrorCode::ReturnHasExpression, keyword});
  // Convert as if by assignment (C23 6.8.6.4p3).
  else if (const auto converted = convert_for_assignment(*value, {result, {}}, ctx); !converted)
    return std::unexpected(ParseError{ParseErrorCode::InvalidReturnValue, value->site});
  else return *converted;
}

} // namespace

std::expected<Statement, ParseError> read_return_statement(ParserTokens &tokens, CompileContext &ctx,
                                                           ScopedSymbolTable &symbols,
                                                           const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  const auto value = read_return_value(tokens, ctx, symbols, keyword, function.result);
  if (!value) return std::unexpected(value.error());
  else if (const auto closed = read_punct(tokens, Punct::Semi); !closed) return std::unexpected(closed.error());
  else return Statement{keyword, ReturnStatement{*value}};
}

} // namespace pepp::tc::c
