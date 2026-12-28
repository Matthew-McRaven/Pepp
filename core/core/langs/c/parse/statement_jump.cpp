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
#include "core/langs/c/parse/statement_jump.hpp"

namespace pepp::tc::c {

namespace {

// ';' (C23 6.8.6)
// Returns the jump statement. Recovery skips through the next ';', so callers must reject a misplaced jump first.
std::expected<Statement, ParseError> parse_jump_semicolon(ParserTokens &tokens, const Token &keyword,
                                                          StatementNode node) {
  if (const auto closed = read_punct(tokens, Punct::Semi); !closed) return std::unexpected(closed.error());
  else return Statement{keyword, node};
}

} // namespace

std::expected<Statement, ParseError> parse_goto_statement(ParserTokens &tokens, const CompileContext &ctx,
                                                          const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  const auto name = read_name(tokens, ctx);
  if (!name) return std::unexpected(name.error());
  const auto jump = parse_jump_semicolon(tokens, keyword, GotoStatement{name->ident_id()});
  // A label may follow its 'goto', so parse_function_body checks each target after the body.
  if (jump) function.label_names->goto_labels.push_back(*name);
  return jump;
}

std::expected<Statement, ParseError> parse_break_statement(ParserTokens &tokens, const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  // A 'break' must be in a switch body or loop body (C23 6.8.6.3p1).
  if (!function.break_scope) return std::unexpected(ParseError{ParseErrorCode::BreakNotInLoopOrSwitch, keyword});
  else return parse_jump_semicolon(tokens, keyword, BreakStatement{});
}

std::expected<Statement, ParseError> parse_continue_statement(ParserTokens &tokens, const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  // A 'continue' must be in a loop body (C23 6.8.6.2p1).
  if (!function.continue_scope) return std::unexpected(ParseError{ParseErrorCode::ContinueNotInLoop, keyword});
  else return parse_jump_semicolon(tokens, keyword, ContinueStatement{});
}

} // namespace pepp::tc::c
