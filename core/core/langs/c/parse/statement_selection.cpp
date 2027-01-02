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
#include <utility>
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/statement.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// ['else' <secondary-block>] (C23 6.8.4)
// Returns the secondary block, or null if no 'else' comes next.
const Statement *parse_else_body(ParserState &parser, const FunctionScopeInfo &function) {
  // The innermost recursive call peeks first, so each 'else' binds to the nearest 'if' (C23 6.8.4.1p3).
  if (keyword_at(parser.tokens.peek(), parser.ctx) != Keyword::Else) return nullptr;
  parser.tokens.advance();
  if (!function.innermost_switch) return parse_secondary_block(parser, function);
  // Control never flows from the first block into the 'else', so set aside the declarations pending there.
  auto &pending = function.innermost_switch->pending_fallthroughs;
  const auto from_first_block = std::exchange(pending, {});
  const auto body = parse_secondary_block(parser, function);
  pending.insert(pending.begin(), from_first_block.begin(), from_first_block.end());
  return body;
}

// <expression> (C23 6.5.17)
// Returns the controlling expression as an rvalue. The integer promotions determine its type (C23 6.8.4.2p5). Throws
// ParseError for a non-integer type (C23 6.8.4.2p1).
Expression parse_switch_condition(ParserState &parser) {
  const auto expression = parse_expression(parser);
  // Compute a bit-field's promoted type before converting, since the conversion hides the field's width.
  const auto value = decay(expression, parser.ctx);
  const auto promoted = integer_promotion(bit_field_promoted_type(value, parser.ctx), parser.ctx.builtin_types());
  if (!promoted) throw ParseError{ParseErrorCode::StatementRequiresInteger, expression.site};
  else return convert_implicitly(value, *promoted, parser.ctx);
}

} // namespace

Statement parse_if_statement(ParserState &parser, const FunctionScopeInfo &function) {
  const Token &keyword = parser.tokens.advance();
  // Tags and enumeration constants declared in the condition end with the if statement, a block (C23 6.8p1, p3).
  const ParseScope scope(parser.symbols);
  const auto condition = parse_parenthesized(parser, [&] { return parse_controlling_expression(parser); });
  const auto when_true = parse_secondary_block(parser, function);
  const auto when_false = parse_else_body(parser, function);
  return Statement{keyword, IfStatement{condition, when_true, when_false}};
}

Statement parse_switch_statement(ParserState &parser, const FunctionScopeInfo &function) {
  const Token &keyword = parser.tokens.advance();
  // Tags and enumeration constants declared in the condition end with the switch statement, a block (C23 6.8p1, p3).
  const ParseScope scope(parser.symbols);
  const auto condition = parse_parenthesized(parser, [&] { return parse_switch_condition(parser); });
  SwitchInfo switch_info{.type = condition.type.type,
                         .variably_modified = parser.symbols.innermost_variably_modified()};
  // The body accepts 'break' (C23 6.8.6.3p1), and inherits 'continue' from an enclosing loop (C23 6.8.6.2p1).
  FunctionScopeInfo body_function = function;
  body_function.break_scope = true;
  body_function.innermost_switch = &switch_info;
  const auto body = parse_secondary_block(parser, body_function);
  report_pending_fallthroughs(body_function, parser.ctx);
  return Statement{keyword, SwitchStatement{condition, body}};
}

} // namespace pepp::tc::c
