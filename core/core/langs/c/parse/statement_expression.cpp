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
#include "core/langs/c/parse/statement_expression.hpp"
#include "core/langs/c/parse/expression_comma.hpp"

namespace pepp::tc::c {

std::expected<Statement, ParseError> read_expression_statement(ParserTokens &tokens, CompileContext &ctx,
                                                               ScopedSymbolTable &symbols) {
  const SourceSite start = tokens.peek();
  if (match(tokens, Punct::Semi)) return Statement{start, ExpressionStatement{}};
  else if (const auto value = read_comma_expression(tokens, ctx, symbols); !value)
    return std::unexpected(value.error());
  else if (const auto closed = read_punct(tokens, Punct::Semi); !closed) return std::unexpected(closed.error());
  else return Statement{start, ExpressionStatement{*value}};
}

} // namespace pepp::tc::c
