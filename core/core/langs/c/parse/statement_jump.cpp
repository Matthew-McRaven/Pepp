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
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/statement.hpp"

namespace pepp::tc::c {

namespace {

// ';' (C23 6.8.6)
// Returns the jump statement. Recovery skips through the next ';', so callers must reject a misplaced jump first.
Statement parse_jump_semicolon(Tokens &tokens, const Token &keyword, StatementNode node) {
  expect_punct(tokens, Punct::Semi);
  return Statement{keyword, node};
}

// [<expression>] (C23 6.8.6)
// Returns the expression converted to the result type, or nullopt for 'return;'. A void function accepts only
// 'return;', and any other function requires an expression (C23 6.8.6.4p1).
std::optional<Expression> parse_return_value(ParserState &parser, const Token &keyword, TypeRef result) {
  if (next_is(parser.tokens, Punct::Semi)) {
    if (is_void(result)) return std::nullopt;
    else throw ParseError{ParseErrorCode::ReturnMissingExpression, keyword};
  } else if (const auto value = parse_expression(parser); is_void(result))
    throw ParseError{ParseErrorCode::ReturnHasExpression, keyword};
  // Convert as if by assignment (C23 6.8.6.4p3).
  else if (const auto converted = convert_for_assignment(value, {result, {}}, parser.ctx); !converted)
    throw ParseError{ParseErrorCode::InvalidReturnValue, value.site};
  else return *converted;
}

} // namespace

Statement parse_goto_statement(Tokens &tokens, const CompileContext &ctx, const ScopedSymbolTable &symbols,
                               const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  const auto name = expect_name(tokens, ctx);
  const auto jump = parse_jump_semicolon(tokens, keyword, GotoStatement{name.ident_id()});
  // A label may follow its 'goto', so parse_function_body checks each target after the body.
  function.label_names->goto_labels.push_back({name, symbols.innermost_variably_modified()});
  return jump;
}

Statement parse_break_statement(Tokens &tokens, const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  // A 'break' must be in a switch body or loop body (C23 6.8.6.3p1).
  if (!function.break_scope) throw ParseError{ParseErrorCode::BreakNotInLoopOrSwitch, keyword};
  else return parse_jump_semicolon(tokens, keyword, BreakStatement{});
}

Statement parse_continue_statement(Tokens &tokens, const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  // A 'continue' must be in a loop body (C23 6.8.6.2p1).
  if (!function.continue_scope) throw ParseError{ParseErrorCode::ContinueNotInLoop, keyword};
  else return parse_jump_semicolon(tokens, keyword, ContinueStatement{});
}

Statement parse_return_statement(ParserState &parser) {
  const Token &keyword = parser.tokens.advance();
  const auto value = parse_return_value(parser, keyword, parser.function_type->result);
  return parse_jump_semicolon(parser.tokens, keyword, ReturnStatement{value});
}

} // namespace pepp::tc::c
