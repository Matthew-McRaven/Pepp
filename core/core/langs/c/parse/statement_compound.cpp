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
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/recovery.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/statement_expression.hpp"
#include "core/langs/c/parse/statement_return.hpp"

namespace pepp::tc::c {

namespace {

// Returns true if the token starts a <declaration>, including a static assertion (C23 6.7p1).
bool starts_declaration(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  return keyword_at(token, ctx) == Keyword::StaticAssert || starts_specifier(token, ctx, symbols);
}

// <declaration> (C23 6.7)
// Returns a declaration statement, and adds its names to the innermost scope.
std::expected<Statement, ParseError> read_declaration_statement(ParserTokens &tokens, CompileContext &ctx,
                                                                ScopedSymbolTable &symbols) {
  const SourceSite start = tokens.peek();
  std::vector<Declaration> declarations;
  if (const auto read = read_declaration(tokens, ctx, symbols, declarations); !read)
    return std::unexpected(read.error());
  const auto stored_declarations = ctx.long_arena().copy_array(std::span<const Declaration>(declarations));
  return Statement{start, DeclarationStatement{stored_declarations}};
}

// <compound-statement> ::= '{' [<block-item-list>] '}' (C23 6.8.2)
// Reads a nested block in its own scope (C23 6.2.1p4) and returns it as a statement. The next token must be the '{'.
std::expected<Statement, ParseError> read_nested_block(ParserTokens &tokens, CompileContext &ctx,
                                                       ScopedSymbolTable &symbols, const FunctionScopeInfo &function) {
  const SourceSite open = tokens.peek();
  const ParseScope scope(symbols);
  const auto block = read_compound_statement(tokens, ctx, symbols, function);
  if (!block) return std::unexpected(block.error());
  else return Statement{open, *block};
}

// <block-item> ::= <declaration> | <unlabeled-statement> | <label> (C23 6.8.2)
// Returns the block item as a statement. Rejects selection and iteration statements, the labels 'case' and 'default',
// and the jumps 'goto', 'break' and 'continue'.
std::expected<Statement, ParseError> read_block_item(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, const FunctionScopeInfo &function) {
  const Token &token = tokens.peek();
  if (starts_declaration(token, ctx, symbols)) return read_declaration_statement(tokens, ctx, symbols);
  else if (next_is(tokens, Punct::LCurly)) return read_nested_block(tokens, ctx, symbols, function);
  else if (const auto keyword = keyword_at(token, ctx); keyword == Keyword::Return)
    return read_return_statement(tokens, ctx, symbols, function);
  else if (keyword && is_statement_keyword(*keyword))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::UnsupportedStatement, .site = token, .prefer_token_diagnostic = true});
  else return read_expression_statement(tokens, ctx, symbols);
}

} // namespace

std::expected<CompoundStatement, ParseError> read_compound_statement(ParserTokens &tokens, CompileContext &ctx,
                                                                     ScopedSymbolTable &symbols,
                                                                     const FunctionScopeInfo &function) {
  tokens.advance();
  std::vector<Statement> statements;
  while (!tokens.peek().is_eof() && !next_is(tokens, Punct::RCurly)) {
    ParserTokens::Checkpoint checkpoint(tokens);
    const auto item = read_block_item(tokens, ctx, symbols, function);
    if (item) statements.push_back(*item);
    // At EOF recovery has nothing to skip, so return the error for the top level to report once.
    else if (tokens.peek().is_eof()) return std::unexpected(item.error());
    else {
      report_parse_error(ctx, item.error(), tokens.peek());
      // The loop advances, since read_declaration reads a leading specifier and recovery skips any other token.
      recover_declaration(tokens, tokens.matched_after(checkpoint.token_index()), ctx, symbols, item.error().code);
    }
  }
  if (const auto closed = read_punct(tokens, Punct::RCurly); !closed) return std::unexpected(closed.error());
  return CompoundStatement{ctx.long_arena().copy_array(std::span<const Statement>(statements))};
}

} // namespace pepp::tc::c
