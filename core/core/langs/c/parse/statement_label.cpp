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
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/gnu_attribute.hpp"
#include "core/langs/c/parse/statement.hpp"

namespace pepp::tc::c {

namespace {

// <constant-expression> ':' (C23 6.8.1)
// Returns the case label with no statement, and records its value in the switch.
Statement parse_case_label(ParserState &parser, const Token &keyword, SwitchInfo &switch_info) {
  const auto expression = parse_conditional_expression(parser);
  // The expression must be an integer constant expression (C23 6.8.4.2p3).
  const auto value = evaluate_integer_constant(expression);
  if (!value) throw to_parse_error(value.error());
  const IntegerValue converted = convert_integer(*value, switch_info.type);
  // Consume the ':' before the duplicate check, since recovery resumes at the next token.
  expect_punct(parser.tokens, Punct::Colon);
  // After conversion, the case values of one switch must differ (C23 6.8.4.2p3).
  if (!switch_info.case_values.insert(converted.bits).second)
    throw ParseError{ParseErrorCode::DuplicateCase, expression.site};
  else return Statement{keyword, LabeledStatement{CaseLabel{converted}, nullptr}};
}

// ':' (C23 6.8.1)
// Returns the default label with no statement, and records it in the switch.
Statement parse_default_label(Cursor &tokens, const Token &keyword, SwitchInfo &switch_info) {
  expect_punct(tokens, Punct::Colon);
  // A switch has at most one default label (C23 6.8.4.2p3).
  if (std::exchange(switch_info.has_default, true)) throw ParseError{ParseErrorCode::MultipleDefaultLabels, keyword};
  else return Statement{keyword, LabeledStatement{DefaultLabel{}, nullptr}};
}

// <identifier> ':' (C23 6.8.1)
// Returns the label with no statement, and records its name in the function.
Statement parse_identifier_label(ParserState &parser, const Token &name, LabelNames &labels) {
  parser.tokens.advance();
  // A label name is unique in its function (C23 6.8.1p3).
  if (!labels.defined.emplace(name.ident_id(), parser.symbols.innermost_variably_modified()).second)
    throw error_at(ParseErrorCode::LabelRedefinition, name);
  else return Statement{name, LabeledStatement{name.ident_id(), nullptr}};
}

// Report a case or default label in the scope of an identifier with a variably modified type, unless the whole switch
// is in that scope (C23 6.8.4.2p2).
void check_switch_jump(const Token &keyword, const SwitchInfo &switch_info, const ParserState &parser) {
  const auto *target = parser.symbols.innermost_variably_modified();
  if (enters_variably_modified_scope(switch_info.variably_modified, target))
    report_error(parser.ctx,
                 {ParseErrorCode::SwitchIntoVariablyModifiedScope, keyword, parser.ctx.idents().text(target->name),
                  target->site},
                 keyword);
}

// Counts a 'case' at the next token against the innermost switch while the parser reads its statement. Throws at the
// 'case' if the depth would exceed max_case_label_depth.
struct CaseLabelScope {
  CaseLabelScope(ParserState &parser, SwitchInfo *innermost_switch)
      : switch_info(keyword_at(parser.tokens.peek(), parser.ctx) == Keyword::Case ? innermost_switch : nullptr) {
    if (!switch_info) return;
    else if (switch_info->case_label_depth == max_case_label_depth)
      throw ParseError{ParseErrorCode::CaseLabelDepthExceeded, parser.tokens.peek()};
    ++switch_info->case_label_depth;
  }
  ~CaseLabelScope() {
    if (switch_info) --switch_info->case_label_depth;
  }
  CaseLabelScope(const CaseLabelScope &) = delete;
  CaseLabelScope &operator=(const CaseLabelScope &) = delete;

  SwitchInfo *switch_info;
};

// <label> ::= <identifier> ':' | 'case' <constant-expression> ':' | 'default' ':' (C23 6.8.1)
// Returns the label with no statement. The next tokens must start a label.
Statement parse_label(ParserState &parser, const FunctionScopeInfo &function) {
  const Token &first = parser.tokens.advance();
  const auto keyword = keyword_at(first, parser.ctx);
  if (!keyword) {
    report_pending_fallthroughs(function, parser.ctx);
    return parse_identifier_label(parser, first, *function.label_names);
  }
  // A case or default label may appear only in a switch statement (C23 6.8.1p2).
  else if (!function.innermost_switch) {
    const auto code = keyword == Keyword::Case ? ParseErrorCode::CaseNotInSwitch : ParseErrorCode::DefaultNotInSwitch;
    throw ParseError{code, first};
  }
  auto &switch_info = *function.innermost_switch;
  switch_info.pending_fallthroughs.clear();
  const auto label = keyword == Keyword::Case ? parse_case_label(parser, first, switch_info)
                                              : parse_default_label(parser.tokens, first, switch_info);
  check_switch_jump(first, switch_info, parser);
  return label;
}

// Returns the GNU attributes that form an attribute declaration with the next ';', or none. Reports any others that may
// not appear after the label.
AttributeSpecifiers parse_gnu_label_attributes(ParserState &parser, const FunctionScopeInfo &function,
                                               bool is_identifier_label) {
  const auto attributes = parse_gnu_attributes(parser.tokens, parser.ctx);
  if (is_identifier_label) report_misplaced_attributes(attributes, AttributeSubject::Label, parser.ctx);
  else if (next_is(parser.tokens, Punct::Semi)) return attributes;
  else report_misplaced_statement_attributes(parser, function, attributes);
  return {};
}

} // namespace

bool starts_label(Cursor &tokens, const CompileContext &ctx) {
  const auto keyword = keyword_at(tokens.peek(), ctx);
  if (keyword == Keyword::Case || keyword == Keyword::Default) return true;
  else return next_is_name_then(tokens, ctx, Punct::Colon);
}

Statement parse_labeled_statement(ParserState &parser, const FunctionScopeInfo &function) {
  const CaseLabelScope case_label(parser, function.innermost_switch);
  const bool is_identifier_label = !keyword_at(parser.tokens.peek(), parser.ctx);
  auto label = parse_label(parser, function);
  const auto gnu_attributes = parse_gnu_label_attributes(parser, function, is_identifier_label);
  const auto substatement = gnu_attributes.site ? parse_attribute_declaration(parser, function, gnu_attributes)
                                                : parse_statement(parser, function);
  std::get<LabeledStatement>(label.node).substatement = parser.ctx.long_arena().make<Statement>(substatement);
  return label;
}

Statement parse_block_item_label(ParserState &parser, const FunctionScopeInfo &function) {
  const CaseLabelScope case_label(parser, function.innermost_switch);
  const bool is_identifier_label = !keyword_at(parser.tokens.peek(), parser.ctx);
  auto label = parse_label(parser, function);
  // In C23, leave GNU attributes after a case or default label for the next declaration.
  AttributeSpecifiers gnu_attributes;
  if (is_identifier_label || parser.ctx.options().std < LangStandard::C23)
    gnu_attributes = parse_gnu_label_attributes(parser, function, is_identifier_label);
  // Attributes start the next block item, so the label takes a null statement (C23 6.8.2p2).
  if (starts_attribute_specifier(parser.tokens) || keyword_at(parser.tokens.peek(), parser.ctx) == Keyword::Attribute)
    return label;
  // starts_declaration accepts a typedef name even before ':', so test for a label first.
  const bool precedes_label = starts_label(parser.tokens, parser.ctx);
  const Token &next = parser.tokens.peek();
  const bool ends_block = next_is(parser.tokens, Punct::RBrace);
  if (!precedes_label && (ends_block || starts_declaration(next, parser.ctx, parser.symbols))) {
    // Only C23 lets a label precede a declaration or a '}' (C23 6.8.2p1).
    if (parser.ctx.options().std >= LangStandard::C23) return label;
    const auto code = ends_block ? ParseErrorCode::LabelEndOfCompoundStatementRequiresC23
                                 : ParseErrorCode::LabelFollowedByDeclarationRequiresC23;
    throw ParseError{code, next};
  }
  // Read a following label as a block item too, since a declaration or '}' may follow it (e.g., 'case 1: case 2: }').
  const auto substatement = precedes_label        ? parse_block_item_label(parser, function)
                            : gnu_attributes.site ? parse_attribute_declaration(parser, function, gnu_attributes)
                                                  : parse_statement(parser, function);
  std::get<LabeledStatement>(label.node).substatement = parser.ctx.long_arena().make<Statement>(substatement);
  return label;
}

} // namespace pepp::tc::c
