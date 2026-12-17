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
#include <span>
#include <vector>
#include "core/langs/c/parse/declaration.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/recovery.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/statement.hpp"
#include "core/langs/c/parse/statement_label.hpp"

namespace pepp::tc::c {

bool starts_declaration(const Token &token, const CompileContext &ctx, const ScopedSymbolTable &symbols) {
  return keyword_at(token, ctx) == Keyword::StaticAssert || starts_specifier(token, ctx, symbols);
}

std::expected<Statement, ParseError> read_declaration_statement(ParserTokens &tokens, CompileContext &ctx,
                                                                ScopedSymbolTable &symbols) {
  const SourceSite start = tokens.peek();
  std::vector<Declaration> declarations;
  if (const auto read = read_declaration(tokens, ctx, symbols, declarations); !read)
    return std::unexpected(read.error());
  const auto stored_declarations = ctx.long_arena().copy_array(std::span<const Declaration>(declarations));
  return Statement{start, DeclarationStatement{stored_declarations}};
}

namespace {

// Record each definition of a modifiable object with static or thread storage duration (C23 6.7.4p3) for
// report_inline_statics. Callers must pass the block-scope declarations of an 'inline' function with external linkage.
void record_inline_statics(ScopedSymbolTable &symbols, IdentID function, std::span<const Declaration> declarations) {
  for (const auto &declaration : declarations)
    // 'thread_local' needs 'static' or 'extern' at block scope (C23 6.7.1p3), so testing 'static' finds every
    // definition. 'extern' defines nothing.
    if (declaration.storage == StorageClass::Static && !has_const_element_or_member(declaration.type))
      symbols.record_inline_static({function, declaration.name_site});
}

// <block-item> ::= <declaration> | <unlabeled-statement> | <label> (C23 6.8.2)
// Returns the block item as a statement.
std::expected<Statement, ParseError> read_block_item(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, const FunctionScopeInfo &function) {
  // starts_declaration accepts a typedef name even before ':', so test for a label first.
  if (starts_label(tokens, ctx)) return read_block_item_label(tokens, ctx, symbols, function);
  else if (!starts_declaration(tokens.peek(), ctx, symbols)) return read_statement(tokens, ctx, symbols, function);
  const auto statement = read_declaration_statement(tokens, ctx, symbols);
  if (statement && function.inline_function)
    record_inline_statics(symbols, function.inline_function,
                          std::get<DeclarationStatement>(statement->node).declarations);
  return statement;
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
