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
#include "core/langs/c/parse/statement_compound.hpp"
#include <vector>
#include "core/langs/c/parse/statement_return.hpp"

namespace pepp::tc::c {

namespace {

// <block-item> ::= <declaration> | <unlabeled-statement> | <label> (C23 6.8.2)
// Returns the statement starting at 'return', and rejects every other item.
std::expected<Statement, ParseError> read_block_item(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, const FunctionScopeInfo &function) {
  if (keyword_at(tokens.peek(), ctx) == Keyword::Return) return read_return_statement(tokens, ctx, symbols, function);
  else
    return std::unexpected(ParseError{
        .code = ParseErrorCode::UnsupportedStatement, .site = tokens.peek(), .prefer_token_diagnostic = true});
}

} // namespace

std::expected<CompoundStatement, ParseError> read_compound_statement(ParserTokens &tokens, CompileContext &ctx,
                                                                     ScopedSymbolTable &symbols,
                                                                     const FunctionScopeInfo &function) {
  tokens.advance();
  std::vector<Statement> statements;
  while (!tokens.peek().is_eof() && !next_is(tokens, Punct::RCurly)) {
    const auto item = read_block_item(tokens, ctx, symbols, function);
    if (!item) return std::unexpected(item.error());
    statements.push_back(*item);
  }
  if (const auto closed = read_punct(tokens, Punct::RCurly); !closed) return std::unexpected(closed.error());
  return CompoundStatement{ctx.long_arena().copy_array(std::span<const Statement>(statements))};
}

} // namespace pepp::tc::c
