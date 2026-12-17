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
#include "core/langs/c/parse/statement_switch.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression_comma.hpp"
#include "core/langs/c/parse/statement.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// <expression> (C23 6.5.17)
// Returns the controlling expression as an rvalue of its promoted type, or an error for a non-integer type
// (C23 6.8.4.2p1, p5).
std::expected<Expression, ParseError> read_switch_condition(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols) {
  const auto expression = read_comma_expression(tokens, ctx, symbols);
  if (!expression) return expression;
  // Compute a bit-field's promoted type before converting, since the conversion hides the field's width.
  const auto value = decay(*expression, ctx);
  const auto promoted = integer_promotion(bit_field_promoted_type(value, ctx), ctx.builtin_types());
  if (!promoted) return std::unexpected(ParseError{ParseErrorCode::StatementRequiresInteger, expression->site});
  else return convert_implicitly(value, *promoted, ctx);
}

} // namespace

std::expected<Statement, ParseError> read_switch_statement(ParserTokens &tokens, CompileContext &ctx,
                                                           ScopedSymbolTable &symbols,
                                                           const FunctionScopeInfo &function) {
  const Token &keyword = tokens.advance();
  // Tags and enumeration constants declared in the condition end with the switch statement, a block (C23 6.8p1, p3).
  const ParseScope scope(symbols);
  const auto condition = read_parenthesized(tokens, [&] { return read_switch_condition(tokens, ctx, symbols); });
  if (!condition) return std::unexpected(condition.error());
  SwitchInfo switch_info{.type = condition->type.type};
  // The body accepts 'break' (C23 6.8.6.3p1), and inherits 'continue' from an enclosing loop (C23 6.8.6.2p1).
  FunctionScopeInfo body_function = function;
  body_function.break_scope = true;
  body_function.innermost_switch = &switch_info;
  const auto body = read_secondary_block(tokens, ctx, symbols, body_function);
  if (!body) return std::unexpected(body.error());
  return Statement{keyword, SwitchStatement{*condition, *body}};
}

} // namespace pepp::tc::c
