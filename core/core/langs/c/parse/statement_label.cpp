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
#include "core/langs/c/parse/statement_label.hpp"
#include <utility>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/statement.hpp"
#include "core/langs/c/parse/statement_compound.hpp"

namespace pepp::tc::c {

namespace {

// <constant-expression> ':' (C23 6.8.1)
// Returns the case label with no statement, and records its value in the switch.
std::expected<Statement, ParseError> read_case_label(ParserTokens &tokens, CompileContext &ctx,
                                                     ScopedSymbolTable &symbols, const Token &keyword,
                                                     SwitchInfo &switch_info) {
  const auto expression = read_conditional_expression(tokens, ctx, symbols);
  if (!expression) return std::unexpected(expression.error());
  // The expression must be an integer constant expression (C23 6.8.4.2p3).
  const auto value = evaluate_integer_constant(*expression);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  const IntegerValue converted = convert_integer(*value, switch_info.type);
  // Consume the ':' before the duplicate check, since recovery resumes at the next token.
  if (const auto colon = read_punct(tokens, Punct::Colon); !colon) return std::unexpected(colon.error());
  // After conversion, the case values of one switch must differ (C23 6.8.4.2p3).
  else if (!switch_info.case_values.insert(converted.bits).second)
    return std::unexpected(ParseError{ParseErrorCode::DuplicateCase, expression->site});
  else return Statement{keyword, CaseStatement{converted, nullptr}};
}

// ':' (C23 6.8.1)
// Returns the default label with no statement, and records it in the switch.
std::expected<Statement, ParseError> read_default_label(ParserTokens &tokens, const Token &keyword,
                                                        SwitchInfo &switch_info) {
  if (const auto colon = read_punct(tokens, Punct::Colon); !colon) return std::unexpected(colon.error());
  // A switch has at most one default label (C23 6.8.4.2p3).
  else if (std::exchange(switch_info.has_default, true))
    return std::unexpected(ParseError{ParseErrorCode::MultipleDefaultLabels, keyword});
  else return Statement{keyword, DefaultStatement{nullptr}};
}

// <identifier> ':' (C23 6.8.1)
// Returns the label with no statement, and records its name in the function.
std::expected<Statement, ParseError> read_identifier_label(ParserTokens &tokens, const Token &name,
                                                           LabelNames &labels) {
  tokens.advance();
  // A label name is unique in its function (C23 6.8.1p3).
  if (!labels.defined.insert(name.ident_id()).second)
    return std::unexpected(error_at(ParseErrorCode::LabelRedefinition, name));
  else return Statement{name, LabelStatement{name.ident_id(), nullptr}};
}

// <label> ::= <identifier> ':' | 'case' <constant-expression> ':' | 'default' ':' (C23 6.8.1)
// Returns the label with no statement. The next tokens must start a label.
std::expected<Statement, ParseError> read_label(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols,
                                                const FunctionScopeInfo &function) {
  const Token &first = tokens.advance();
  const auto keyword = keyword_at(first, ctx);
  if (!keyword) return read_identifier_label(tokens, first, *function.label_names);
  // A case or default label may appear only in a switch statement (C23 6.8.1p2).
  else if (!function.innermost_switch) {
    const auto code = keyword == Keyword::Case ? ParseErrorCode::CaseNotInSwitch : ParseErrorCode::DefaultNotInSwitch;
    return std::unexpected(ParseError{code, first});
  } else if (keyword == Keyword::Case) return read_case_label(tokens, ctx, symbols, first, *function.innermost_switch);
  else return read_default_label(tokens, first, *function.innermost_switch);
}

// Returns the label with its substatement copied into the long arena.
Statement attach_substatement(Statement label, const Statement &substatement, CompileContext &ctx) {
  const Statement *stored = ctx.long_arena().make<Statement>(substatement);
  if (auto *node = std::get_if<CaseStatement>(&label.node)) node->substatement = stored;
  else if (auto *label_node = std::get_if<LabelStatement>(&label.node)) label_node->substatement = stored;
  else std::get<DefaultStatement>(label.node).substatement = stored;
  return label;
}

} // namespace

bool starts_label(ParserTokens &tokens, const CompileContext &ctx) {
  const auto keyword = keyword_at(tokens.peek(), ctx);
  if (keyword == Keyword::Case || keyword == Keyword::Default) return true;
  ParserTokens::Savepoint lookahead(tokens);
  const bool starts = read_name(tokens, ctx) && next_is(tokens, Punct::Colon);
  lookahead.rollback();
  return starts;
}

std::expected<Statement, ParseError> read_labeled_statement(ParserTokens &tokens, CompileContext &ctx,
                                                            ScopedSymbolTable &symbols,
                                                            const FunctionScopeInfo &function) {
  const auto label = read_label(tokens, ctx, symbols, function);
  if (!label) return label;
  const auto substatement = read_statement(tokens, ctx, symbols, function);
  if (!substatement) return substatement;
  else return attach_substatement(*label, *substatement, ctx);
}

std::expected<Statement, ParseError> read_block_item_label(ParserTokens &tokens, CompileContext &ctx,
                                                           ScopedSymbolTable &symbols,
                                                           const FunctionScopeInfo &function) {
  const auto label = read_label(tokens, ctx, symbols, function);
  if (!label) return label;
  // starts_declaration accepts a typedef name even before ':', so test for a label first.
  const bool precedes_label = starts_label(tokens, ctx);
  const Token &next = tokens.peek();
  const bool ends_block = next_is(tokens, Punct::RCurly);
  if (!precedes_label && (ends_block || starts_declaration(next, ctx, symbols))) {
    // Only C23 lets a label precede a declaration or a '}' (C23 6.8.2p1).
    if (ctx.options().std >= CStd::C23) return label;
    const auto code = ends_block ? ParseErrorCode::LabelEndOfCompoundStatementRequiresC23
                                 : ParseErrorCode::LabelFollowedByDeclarationRequiresC23;
    return std::unexpected(ParseError{code, next});
  }
  // Read a following label as a block item too, since a declaration or '}' may follow it (e.g., 'case 1: case 2: }').
  const auto substatement = precedes_label ? read_block_item_label(tokens, ctx, symbols, function)
                                           : read_statement(tokens, ctx, symbols, function);
  if (!substatement) return substatement;
  else return attach_substatement(*label, *substatement, ctx);
}

} // namespace pepp::tc::c
