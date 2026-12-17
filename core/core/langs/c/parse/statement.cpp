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
#include "core/langs/c/parse/statement.hpp"
#include "core/langs/c/parse/statement_compound.hpp"
#include "core/langs/c/parse/statement_expression.hpp"
#include "core/langs/c/parse/statement_if.hpp"
#include "core/langs/c/parse/statement_return.hpp"

namespace pepp::tc::c {

namespace {

// <compound-statement> ::= '{' [<block-item-list>] '}' (C23 6.8.2)
// Returns the nested block as a statement. The scope of its declarations ends with the block (C23 6.2.1p4). The next
// token must be the '{'.
std::expected<Statement, ParseError> read_nested_block(ParserTokens &tokens, CompileContext &ctx,
                                                       ScopedSymbolTable &symbols, const FunctionScopeInfo &function) {
  const SourceSite open = tokens.peek();
  const ParseScope scope(symbols);
  const auto block = read_compound_statement(tokens, ctx, symbols, function);
  if (!block) return std::unexpected(block.error());
  else return Statement{open, *block};
}

} // namespace

std::expected<Statement, ParseError> read_statement(ParserTokens &tokens, CompileContext &ctx,
                                                    ScopedSymbolTable &symbols, const FunctionScopeInfo &function) {
  const Token &token = tokens.peek();
  if (next_is(tokens, Punct::LCurly)) return read_nested_block(tokens, ctx, symbols, function);
  else if (const auto keyword = keyword_at(token, ctx); keyword == Keyword::Return)
    return read_return_statement(tokens, ctx, symbols, function);
  else if (keyword == Keyword::If) return read_if_statement(tokens, ctx, symbols, function);
  else if (keyword && is_statement_keyword(*keyword))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::UnsupportedStatement, .site = token, .prefer_token_diagnostic = true});
  else return read_expression_statement(tokens, ctx, symbols);
}

std::expected<Statement, ParseError> read_secondary_block(ParserTokens &tokens, CompileContext &ctx,
                                                          ScopedSymbolTable &symbols,
                                                          const FunctionScopeInfo &function) {
  const ParseScope scope(symbols);
  return read_statement(tokens, ctx, symbols, function);
}

} // namespace pepp::tc::c
