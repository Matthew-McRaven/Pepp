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
#include "core/langs/c/parse/statement.hpp"

namespace pepp::tc::c {

namespace {

// Reject an incomplete parameter type, and an incomplete result type other than void (C23 6.9.1p3, 6.7.6.3p3).
void check_definition_types(const Declaration &function, TypeRef result) {
  if (!is_void_or_complete_object(result)) throw ParseError{ParseErrorCode::IncompleteReturn, function.name_site};
  for (const auto &parameter : function.parameters)
    if (!is_complete_object(parameter.type.type)) throw ParseError{ParseErrorCode::IncompleteParameter, parameter.site};
}

// Report each undeclared label once, at its first use in a 'goto' (C23 6.8.6.1p1).
void report_undeclared_labels(CompileContext &ctx, const LabelNames &labels) {
  std::unordered_set<IdentID, bts::handle_hash<IdentID>> reported;
  for (const Token &label : labels.goto_labels)
    if (!labels.defined.contains(label.ident_id()) && reported.insert(label.ident_id()).second)
      report_error(ctx, error_at(ParseErrorCode::UndeclaredLabel, label), label);
}

} // namespace

void parse_function_body(ParserState &parser, Declaration &function, const ScopeDeclarations &prototype_scope) {
  const auto *type = std::get<const FunctionType *>(function.type.type);
  check_definition_types(function, type->result);
  const auto &entry = std::get<FunctionName>(*parser.symbols.lookup(function.name));
  const bool is_external_inline = entry.linkage == Linkage::External && entry.is_inline;
  // The parameter list and the function body form one block (C23 6.8.2p2).
  const ParseScope scope(parser.symbols);
  parser.symbols.define(prototype_scope);
  LabelNames labels;
  const FunctionScopeInfo info{.label_names = &labels,
                               .inline_function = is_external_inline ? function.name : IdentID{}};
  ParserState body_parser = parser;
  body_parser.function_type = type;
  body_parser.function_name = function.name;
  const DeprecatedEntityScope deprecated_scope(body_parser, entry.deprecated);
  function.body = parse_compound_statement(body_parser, info);
  report_undeclared_labels(parser.ctx, labels);
}

} // namespace pepp::tc::c
