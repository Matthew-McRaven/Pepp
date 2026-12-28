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
std::expected<Statement, ParseError> parse_nested_block(ParserState &parser, const FunctionScopeInfo &function) {
  const SourceSite open = parser.tokens.peek();
  const ParseScope scope(parser.symbols);
  const auto block = parse_compound_statement(parser, function);
  if (!block) return std::unexpected(block.error());
  else return Statement{open, *block};
}

} // namespace

std::expected<Statement, ParseError> parse_statement(ParserState &parser, const FunctionScopeInfo &function) {
  if (next_is(parser.tokens, Punct::LBrace)) return parse_nested_block(parser, function);
  else if (const auto keyword = keyword_at(parser.tokens.peek(), parser.ctx); keyword == Keyword::Return)
    return parse_return_statement(parser, function);
  else if (keyword == Keyword::If) return parse_if_statement(parser, function);
  else if (keyword == Keyword::Switch) return parse_switch_statement(parser, function);
  else if (keyword == Keyword::While) return parse_while_statement(parser, function);
  else if (keyword == Keyword::Do) return parse_do_statement(parser, function);
  else if (keyword == Keyword::For) return parse_for_statement(parser, function);
  else if (keyword == Keyword::Break) return parse_break_statement(parser.tokens, function);
  else if (keyword == Keyword::Continue) return parse_continue_statement(parser.tokens, function);
  else if (keyword == Keyword::Goto) return parse_goto_statement(parser.tokens, parser.ctx, function);
  else if (starts_label(parser.tokens, parser.ctx)) return parse_labeled_statement(parser, function);
  else return parse_expression_statement(parser);
}

std::expected<const Statement *, ParseError> parse_secondary_block(ParserState &parser,
                                                                   const FunctionScopeInfo &function) {
  const ParseScope scope(parser.symbols);
  const auto statement = parse_statement(parser, function);
  if (!statement) return std::unexpected(statement.error());
  else return parser.ctx.long_arena().make<Statement>(*statement);
}

std::expected<Expression, ParseError> parse_controlling_expression(ParserState &parser) {
  if (const auto expression = parse_expression(parser); !expression) return expression;
  else if (const auto value = convert_to_rvalue(*expression, parser.ctx); !is_scalar(value.type.type))
    return std::unexpected(ParseError{ParseErrorCode::StatementRequiresScalar, expression->site});
  else return value;
}

} // namespace pepp::tc::c
