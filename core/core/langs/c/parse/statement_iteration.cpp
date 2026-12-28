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
std::expected<const Statement *, ParseError> parse_loop_body(ParserState &parser, FunctionScopeInfo function) {
  function.break_scope = function.continue_scope = true;
  return parse_secondary_block(parser, function);
}

// 'while' '(' <expression> ')' ';' (C23 6.8.5)
// Returns the controlling expression of a 'do' statement.
std::expected<Expression, ParseError> parse_do_condition(ParserState &parser) {
  if (keyword_at(parser.tokens.peek(), parser.ctx) != Keyword::While)
    return std::unexpected(missing_syntax(ParseErrorCode::ExpectedWhile, parser.tokens));
  parser.tokens.advance();
  const auto condition = parse_parenthesized(parser.tokens, [&] { return parse_controlling_expression(parser); });
  if (!condition) return condition;
  else if (const auto closed = read_punct(parser.tokens, Punct::Semi); !closed) return std::unexpected(closed.error());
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
std::expected<const Statement *, ParseError> parse_for_init(ParserState &parser) {
  if (match(parser.tokens, Punct::Semi)) return nullptr;
  const Token &first = parser.tokens.peek();
  const bool is_declaration = starts_declaration(first, parser.ctx, parser.symbols);
  if (is_declaration && parser.ctx.options().std < CStd::C99)
    return std::unexpected(ParseError{ParseErrorCode::ForDeclarationRequiresC99, first});
  const auto init = is_declaration ? parse_declaration_statement(parser) : parse_expression_statement(parser);
  if (!init) return std::unexpected(init.error());
  else if (is_declaration) check_for_loop_declarations(first, parser.ctx, parser.symbols);
  return parser.ctx.long_arena().make<Statement>(*init);
}

// [<expression>] ';' (C23 6.8.5)
// Returns the controlling expression of a 'for' statement, or nullopt if it is omitted.
std::expected<std::optional<Expression>, ParseError> parse_for_condition(ParserState &parser) {
  if (match(parser.tokens, Punct::Semi)) return std::nullopt;
  else if (const auto condition = parse_controlling_expression(parser); !condition)
    return std::unexpected(condition.error());
  else if (const auto closed = read_punct(parser.tokens, Punct::Semi); !closed) return std::unexpected(closed.error());
  else return *condition;
}

// [<expression>] (C23 6.8.5)
// Returns expression-3 of a 'for' statement, or nullopt if it is omitted. Leaves the ')' unconsumed.
std::expected<std::optional<Expression>, ParseError> parse_for_increment(ParserState &parser) {
  if (next_is(parser.tokens, Punct::RParen)) return std::nullopt;
  else if (const auto increment = parse_expression(parser); !increment) return std::unexpected(increment.error());
  else return *increment;
}

// [<expression>] ';' [<expression>] ';' [<expression>] (C23 6.8.5)
// <declaration> [<expression>] ';' [<expression>] (C23 6.8.5)
// Returns the clauses between the parentheses as a ForStatement with a null body.
std::expected<ForStatement, ParseError> parse_for_clauses(ParserState &parser) {
  const auto init = parse_for_init(parser);
  if (!init) return std::unexpected(init.error());
  const auto condition = parse_for_condition(parser);
  if (!condition) return std::unexpected(condition.error());
  const auto increment = parse_for_increment(parser);
  if (!increment) return std::unexpected(increment.error());
  return ForStatement{*init, *condition, *increment, nullptr};
}

} // namespace

std::expected<Statement, ParseError> parse_while_statement(ParserState &parser, const FunctionScopeInfo &function) {
  const Token &keyword = parser.tokens.advance();
  // Tags and enumeration constants declared in the condition end with the loop, a block (C23 6.8p1, p3).
  const ParseScope scope(parser.symbols);
  const auto condition = parse_parenthesized(parser.tokens, [&] { return parse_controlling_expression(parser); });
  if (!condition) return std::unexpected(condition.error());
  const auto body = parse_loop_body(parser, function);
  if (!body) return std::unexpected(body.error());
  return Statement{keyword, WhileStatement{*condition, *body}};
}

std::expected<Statement, ParseError> parse_do_statement(ParserState &parser, const FunctionScopeInfo &function) {
  const Token &keyword = parser.tokens.advance();
  // Tags and enumeration constants declared in the condition end with the loop, a block (C23 6.8p1, p3).
  const ParseScope scope(parser.symbols);
  const auto body = parse_loop_body(parser, function);
  if (!body) return std::unexpected(body.error());
  const auto condition = parse_do_condition(parser);
  if (!condition) return std::unexpected(condition.error());
  return Statement{keyword, DoStatement{*body, *condition}};
}

std::expected<Statement, ParseError> parse_for_statement(ParserState &parser, const FunctionScopeInfo &function) {
  const Token &keyword = parser.tokens.advance();
  // The scope of a clause-1 declaration ends with the 'for' statement, a block (C23 6.8p1, p3, 6.8.5.3p1).
  const ParseScope scope(parser.symbols);
  auto node = parse_parenthesized(parser.tokens, [&] { return parse_for_clauses(parser); });
  if (!node) return std::unexpected(node.error());
  const auto body = parse_loop_body(parser, function);
  if (!body) return std::unexpected(body.error());
  node->body = *body;
  return Statement{keyword, *node};
}

} // namespace pepp::tc::c
