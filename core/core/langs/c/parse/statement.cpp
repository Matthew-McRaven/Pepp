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
#include <utility>
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/parse/attribute_warning.hpp"
#include "core/langs/c/parse/conversion.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/gnu_attribute.hpp"
#include "core/langs/c/types/arithmetic.hpp"

namespace pepp::tc::c {

namespace {

// <compound-statement> ::= '{' [<block-item-list>] '}' (C23 6.8.2)
// Returns the nested block as a statement. The scope of its declarations ends with the block (C23 6.2.1p4). The next
// token must be the '{'.
Statement parse_nested_block(ParserState &parser, const FunctionScopeInfo &function) {
  const SourceSite open = parser.tokens.peek();
  const ParseScope scope(parser.symbols);
  return Statement{open, parse_compound_statement(parser, function)};
}

} // namespace

void report_misplaced_statement_attributes(ParserState &parser, const FunctionScopeInfo &function,
                                           const AttributeSpecifiers &attributes) {
  const auto declaration_subject =
      function.innermost_switch ? AttributeSubject::SwitchAttributeDeclaration : AttributeSubject::AttributeDeclaration;
  const auto subject = next_is(parser.tokens, Punct::Semi)       ? declaration_subject
                       : starts_label(parser.tokens, parser.ctx) ? AttributeSubject::Label
                                                                 : AttributeSubject::Statement;
  report_misplaced_attributes(attributes, subject, parser.ctx);
}

void report_pending_fallthroughs(const FunctionScopeInfo &function, CompileContext &ctx) {
  if (!function.innermost_switch) return;
  for (const SourceSite site : std::exchange(function.innermost_switch->pending_fallthroughs, {}))
    report_diagnostic(ctx, site, Severity::Warning,
                      "attribute 'fallthrough' not preceding a case label or default label");
}

Statement parse_attribute_declaration(ParserState &parser, const FunctionScopeInfo &function,
                                      const AttributeSpecifiers &attributes) {
  report_pending_fallthroughs(function, parser.ctx);
  report_misplaced_statement_attributes(parser, function, attributes);
  const SourceSite semicolon = parser.tokens.advance();
  if (attributes.contains(StandardAttribute::Fallthrough) && function.innermost_switch)
    function.innermost_switch->pending_fallthroughs.push_back(attributes.site);
  return Statement{semicolon, ExpressionStatement{}};
}

Statement parse_statement(ParserState &parser, const FunctionScopeInfo &function) {
  report_pending_fallthroughs(function, parser.ctx);
  const auto attributes = parse_attribute_specifier_sequence(parser.tokens, parser.ctx);
  // Only a block item may be an attribute declaration (C23 6.7p1, 6.8.2p1).
  if (attributes.site && next_is(parser.tokens, Punct::Semi))
    throw missing_syntax(ParseErrorCode::ExpectedExpression, parser.tokens);
  report_misplaced_statement_attributes(parser, function, attributes);
  if (next_is(parser.tokens, Punct::LBrace)) return parse_nested_block(parser, function);
  else if (const auto keyword = keyword_at(parser.tokens.peek(), parser.ctx); keyword == Keyword::Return)
    return parse_return_statement(parser);
  else if (keyword == Keyword::If) return parse_if_statement(parser, function);
  else if (keyword == Keyword::Switch) return parse_switch_statement(parser, function);
  else if (keyword == Keyword::While) return parse_while_statement(parser, function);
  else if (keyword == Keyword::Do) return parse_do_statement(parser, function);
  else if (keyword == Keyword::For) return parse_for_statement(parser, function);
  else if (keyword == Keyword::Break) return parse_break_statement(parser.tokens, function);
  else if (keyword == Keyword::Continue) return parse_continue_statement(parser.tokens, function);
  else if (keyword == Keyword::Goto) return parse_goto_statement(parser.tokens, parser.ctx, parser.symbols, function);
  else if (keyword == Keyword::Attribute) {
    const auto gnu_attributes = parse_gnu_attributes(parser.tokens, parser.ctx);
    // Only a null statement may start with GNU attributes (e.g., '__attribute__((fallthrough));').
    if (!next_is(parser.tokens, Punct::Semi)) throw missing_syntax(ParseErrorCode::ExpectedSemicolon, parser.tokens);
    return parse_attribute_declaration(parser, function, gnu_attributes);
  } else if (starts_label(parser.tokens, parser.ctx)) return parse_labeled_statement(parser, function);
  else return parse_expression_statement(parser);
}

const Statement *parse_secondary_block(ParserState &parser, const FunctionScopeInfo &function) {
  const ParseScope scope(parser.symbols);
  return parser.ctx.long_arena().make<Statement>(parse_statement(parser, function));
}

Expression parse_controlling_expression(ParserState &parser) {
  const auto expression = parse_expression(parser);
  const auto value = convert_to_rvalue(expression, parser.ctx);
  if (!is_scalar(value.type.type)) throw ParseError{ParseErrorCode::StatementRequiresScalar, expression.site};
  else return value;
}

Statement parse_expression_statement(ParserState &parser) {
  const SourceSite start = parser.tokens.peek();
  if (match(parser.tokens, Punct::Semi)) return Statement{start, ExpressionStatement{}};
  const auto value = parse_expression(parser);
  report_unused_result(parser, value);
  expect_punct(parser.tokens, Punct::Semi);
  return Statement{start, ExpressionStatement{value}};
}

} // namespace pepp::tc::c
