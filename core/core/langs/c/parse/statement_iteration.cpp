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
#include <algorithm>
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/parse/statement.hpp"
#include "core/langs/c/parse/statement_compound.hpp"
#include "core/langs/c/parse/statement_expression.hpp"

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

// Report clause-1 unless it declares only objects with storage class 'auto' or 'register' (C23 6.8.5p3). The innermost
// scope must hold only the names from clause-1.
void check_for_loop_declarations(const Token &first, CompileContext &ctx, const ScopedSymbolTable &symbols) {
  const auto declared = symbols.copy_innermost_scope();
  const auto is_object = [](const auto &entry) { return std::holds_alternative<ObjectName>(entry.second); };
  const auto is_non_local = [&](const auto &entry) {
    return is_object(entry) && std::get<ObjectName>(entry.second).duration != StorageDuration::Automatic;
  };
  // The declaration already consumed its ';', so report the error and keep the statement.
  if (std::ranges::any_of(declared.ordinary, is_non_local))
    report_parse_error(ctx, {ParseErrorCode::NonLocalVariableInFor, first}, first);
  else if (!declared.tags.empty() || !std::ranges::all_of(declared.ordinary, is_object))
    report_parse_error(ctx, {ParseErrorCode::NonVariableDeclarationInFor, first}, first);
}

// [<expression>] ';' (C23 6.8.5)
// <declaration> (C23 6.7)
// Returns clause-1 of a 'for' statement, stored in the long arena, or null if it is omitted.
std::expected<const Statement *, ParseError> read_for_init(ParserTokens &tokens, CompileContext &ctx,
                                                           ScopedSymbolTable &symbols) {
  if (match(tokens, Punct::Semi)) return nullptr;
  const Token &first = tokens.peek();
  const bool is_declaration = starts_declaration(first, ctx, symbols);
  if (is_declaration && ctx.options().std < CStd::C99)
    return std::unexpected(ParseError{ParseErrorCode::ForDeclarationRequiresC99, first});
  const auto init = is_declaration ? read_declaration_statement(tokens, ctx, symbols)
                                   : read_expression_statement(tokens, ctx, symbols);
  if (!init) return std::unexpected(init.error());
  else if (is_declaration) check_for_loop_declarations(first, ctx, symbols);
  return ctx.long_arena().make<Statement>(*init);
}

// [<expression>] ';' (C23 6.8.5)
// Returns the controlling expression of a 'for' statement, or nullopt if it is omitted.
std::expected<std::optional<Expression>, ParseError> read_for_condition(ParserTokens &tokens, CompileContext &ctx,
                                                                        ScopedSymbolTable &symbols) {
  if (match(tokens, Punct::Semi)) return std::nullopt;
  else if (const auto condition = read_controlling_expression(tokens, ctx, symbols); !condition)
    return std::unexpected(condition.error());
  else if (const auto closed = read_punct(tokens, Punct::Semi); !closed) return std::unexpected(closed.error());
  else return *condition;
}

// [<expression>] (C23 6.8.5)
// Returns expression-3 of a 'for' statement, or nullopt if it is omitted. Leaves the ')' unconsumed.
std::expected<std::optional<Expression>, ParseError> read_for_increment(ParserTokens &tokens, CompileContext &ctx,
                                                                        ScopedSymbolTable &symbols) {
  if (next_is(tokens, Punct::RParen)) return std::nullopt;
  else if (const auto increment = read_comma_expression(tokens, ctx, symbols); !increment)
    return std::unexpected(increment.error());
  else return *increment;
}

// [<expression>] ';' [<expression>] ';' [<expression>] (C23 6.8.5)
// <declaration> [<expression>] ';' [<expression>] (C23 6.8.5)
// Returns the clauses between the parentheses as a ForStatement with a null body.
std::expected<ForStatement, ParseError> read_for_clauses(ParserTokens &tokens, CompileContext &ctx,
                                                         ScopedSymbolTable &symbols) {
  const auto init = read_for_init(tokens, ctx, symbols);
  if (!init) return std::unexpected(init.error());
  const auto condition = read_for_condition(tokens, ctx, symbols);
  if (!condition) return std::unexpected(condition.error());
  const auto increment = read_for_increment(tokens, ctx, symbols);
  if (!increment) return std::unexpected(increment.error());
  return ForStatement{*init, *condition, *increment, nullptr};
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

std::expected<Statement, ParseError> read_for_statement(ParserTokens &tokens, CompileContext &ctx,
                                                        ScopedSymbolTable &symbols, const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  // The scope of a clause-1 declaration ends with the 'for' statement, a block (C23 6.8p1, p3, 6.8.5.3p1).
  const ParseScope scope(symbols);
  auto node = read_parenthesized(tokens, [&] { return read_for_clauses(tokens, ctx, symbols); });
  if (!node) return std::unexpected(node.error());
  const auto body = read_loop_body(tokens, ctx, symbols, function);
  if (!body) return std::unexpected(body.error());
  node->body = *body;
  return Statement{keyword, *node};
}

} // namespace pepp::tc::c
