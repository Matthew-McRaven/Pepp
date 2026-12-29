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

// Returns true for a '[*]' outside the parameter's nested parameter lists.
bool has_star_size(const Parameter &parameter) {
  return has_unspecified_size(parameter.type.type) ||
         (parameter.variable_length_array && has_unspecified_size(parameter.variable_length_array));
}

// Reject an incomplete or '[*]' parameter type (C23 6.7.6.3p3, 6.7.6.2p4) and an incomplete non-void result (C23
// 6.9.1p3).
void check_definition_types(const Declaration &function, TypeRef result) {
  if (!is_void_or_complete_object(result)) throw ParseError{ParseErrorCode::IncompleteReturn, function.name_site};
  for (const auto &parameter : function.parameters)
    if (!is_complete_object(parameter.type.type)) throw ParseError{ParseErrorCode::IncompleteParameter, parameter.site};
    else if (has_star_size(parameter)) throw ParseError{ParseErrorCode::StarOutsidePrototype, parameter.site};
}

// Report each undeclared label once, at its first use in a 'goto', and each 'goto' entering the scope of an identifier
// with a variably modified type (C23 6.8.6.1p1).
void report_invalid_gotos(CompileContext &ctx, const LabelNames &labels) {
  std::unordered_set<IdentID, bts::handle_hash<IdentID>> reported;
  for (const auto &[label, jump] : labels.goto_labels)
    if (const auto found = labels.defined.find(label.ident_id()); found == labels.defined.end()) {
      if (reported.insert(label.ident_id()).second)
        report_error(ctx, error_at(ParseErrorCode::UndeclaredLabel, label), label);
    } else if (const auto *target = found->second; enters_variably_modified_scope(jump, target))
      report_error(
          ctx, {ParseErrorCode::GotoIntoVariablyModifiedScope, label, ctx.idents().text(target->name), target->site},
          label);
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
  report_invalid_gotos(parser.ctx, labels);
}

} // namespace pepp::tc::c
