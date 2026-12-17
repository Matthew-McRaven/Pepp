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
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/parse/statement_compound.hpp"
#include "core/langs/c/parse/statement_expression.hpp"
#include "core/langs/c/parse/statement_if.hpp"
#include "core/langs/c/parse/statement_iteration.hpp"
#include "core/langs/c/parse/statement_jump.hpp"
#include "core/langs/c/parse/statement_label.hpp"
#include "core/langs/c/parse/statement_return.hpp"
#include "core/langs/c/parse/statement_switch.hpp"
#include "core/langs/c/types/arithmetic.hpp"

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
  else if (keyword == Keyword::Switch) return read_switch_statement(tokens, ctx, symbols, function);
  else if (starts_label(token, ctx)) return read_labeled_statement(tokens, ctx, symbols, function);
  else if (keyword == Keyword::While) return read_while_statement(tokens, ctx, symbols, function);
  else if (keyword == Keyword::Do) return read_do_statement(tokens, ctx, symbols, function);
  else if (keyword == Keyword::For) return read_for_statement(tokens, ctx, symbols, function);
  else if (keyword == Keyword::Break) return read_break_statement(tokens, function);
  else if (keyword == Keyword::Continue) return read_continue_statement(tokens, function);
  else if (keyword && is_statement_keyword(*keyword))
    return std::unexpected(
        ParseError{.code = ParseErrorCode::UnsupportedStatement, .site = token, .prefer_token_diagnostic = true});
  else return read_expression_statement(tokens, ctx, symbols);
}

std::expected<const Statement *, ParseError> read_secondary_block(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols,
                                                                  const FunctionScopeInfo &function) {
  const ParseScope scope(symbols);
  const auto statement = read_statement(tokens, ctx, symbols, function);
  if (!statement) return std::unexpected(statement.error());
  else return ctx.long_arena().make<Statement>(*statement);
}

std::expected<Expression, ParseError> read_controlling_expression(ParserTokens &tokens, CompileContext &ctx,
                                                                  ScopedSymbolTable &symbols) {
  if (const auto expression = read_comma_expression(tokens, ctx, symbols); !expression) return expression;
  else if (const auto value = convert_to_rvalue(*expression, ctx); !is_scalar(value.type.type))
    return std::unexpected(ParseError{ParseErrorCode::StatementRequiresScalar, expression->site});
  else return value;
}

} // namespace pepp::tc::c
