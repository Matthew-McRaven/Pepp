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
std::expected<Statement, ParseError> read_nested_block(ParserState &parser, const FunctionScopeInfo &function) {
  const SourceSite open = parser.tokens.peek();
  const ParseScope scope(parser.symbols);
  const auto block = read_compound_statement(parser, function);
  if (!block) return std::unexpected(block.error());
  else return Statement{open, *block};
}

} // namespace

std::expected<Statement, ParseError> read_statement(ParserState &parser, const FunctionScopeInfo &function) {
  if (next_is(parser.tokens, Punct::LCurly)) return read_nested_block(parser, function);
  else if (const auto keyword = keyword_at(parser.tokens.peek(), parser.ctx); keyword == Keyword::Return)
    return read_return_statement(parser, function);
  else if (keyword == Keyword::If) return read_if_statement(parser, function);
  else if (keyword == Keyword::Switch) return read_switch_statement(parser, function);
  else if (keyword == Keyword::While) return read_while_statement(parser, function);
  else if (keyword == Keyword::Do) return read_do_statement(parser, function);
  else if (keyword == Keyword::For) return read_for_statement(parser, function);
  else if (keyword == Keyword::Break) return read_break_statement(parser.tokens, function);
  else if (keyword == Keyword::Continue) return read_continue_statement(parser.tokens, function);
  else if (keyword == Keyword::Goto) return read_goto_statement(parser.tokens, parser.ctx, function);
  else if (starts_label(parser.tokens, parser.ctx)) return read_labeled_statement(parser, function);
  else return read_expression_statement(parser);
}

std::expected<const Statement *, ParseError> read_secondary_block(ParserState &parser,
                                                                  const FunctionScopeInfo &function) {
  const ParseScope scope(parser.symbols);
  const auto statement = read_statement(parser, function);
  if (!statement) return std::unexpected(statement.error());
  else return parser.ctx.long_arena().make<Statement>(*statement);
}

std::expected<Expression, ParseError> read_controlling_expression(ParserState &parser) {
  if (const auto expression = read_comma_expression(parser); !expression) return expression;
  else if (const auto value = convert_to_rvalue(*expression, parser.ctx); !is_scalar(value.type.type))
    return std::unexpected(ParseError{ParseErrorCode::StatementRequiresScalar, expression->site});
  else return value;
}

} // namespace pepp::tc::c
