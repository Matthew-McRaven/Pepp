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
#include "core/langs/c/parse/function_body.hpp"
#include <unordered_set>
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/parse/statement_compound.hpp"

namespace pepp::tc::c {

namespace {

// Returns an error for an incomplete result or parameter type (C23 6.9.1p3, 6.7.6.3p3). A void result is allowed.
std::expected<void, ParseError> check_definition_types(const Declaration &function, TypeRef result) {
  if (!is_void_or_complete_object(result))
    return std::unexpected(ParseError{ParseErrorCode::IncompleteReturn, function.name_site});
  for (const auto &parameter : function.parameters)
    if (!is_complete_object(parameter.type.type))
      return std::unexpected(ParseError{ParseErrorCode::IncompleteParameter, parameter.site});
  return {};
}

// Report each undeclared label once, at its first use in a 'goto' (C23 6.8.6.1p1).
void report_undeclared_labels(CompileContext &ctx, const LabelNames &labels) {
  std::unordered_set<IdentID, pepp::handle_hash<IdentID>> reported;
  for (const Token &label : labels.goto_labels)
    if (!labels.defined.contains(label.ident_id()) && reported.insert(label.ident_id()).second)
      report_parse_error(ctx, error_at(ParseErrorCode::UndeclaredLabel, label), label);
}

} // namespace

std::expected<void, ParseError> read_function_body(ParserTokens &tokens, CompileContext &ctx,
                                                   ScopedSymbolTable &symbols, Declaration &function,
                                                   const ScopeDeclarations &prototype_scope) {
  const auto result = std::get<const FunctionType *>(function.type.type)->result;
  if (const auto checked = check_definition_types(function, result); !checked) return checked;
  const auto &entry = std::get<FunctionName>(*symbols.lookup(function.name));
  const bool is_external_inline = entry.linkage == Linkage::External && entry.is_inline;
  // The parameter list and the function body form one block (C23 6.8.2p2).
  const ParseScope scope(symbols);
  symbols.define(prototype_scope);
  LabelNames labels;
  const FunctionScopeInfo info{
      .result = result, .label_names = &labels, .inline_function = is_external_inline ? function.name : IdentID{}};
  const auto body = read_compound_statement(tokens, ctx, symbols, info);
  if (!body) return std::unexpected(body.error());
  report_undeclared_labels(ctx, labels);
  function.body = *body;
  return {};
}

} // namespace pepp::tc::c
