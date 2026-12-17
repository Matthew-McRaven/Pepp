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

} // namespace

std::expected<void, ParseError> read_function_body(ParserTokens &tokens, CompileContext &ctx,
                                                   ScopedSymbolTable &symbols, Declaration &function) {
  const auto result = std::get<const FunctionType *>(function.type.type)->result;
  if (const auto checked = check_definition_types(function, result); !checked) return checked;
  // The parameters and the outermost block share one scope (C23 6.8.2p2).
  const ParseScope scope(symbols);
  for (const auto &parameter : function.parameters)
    if (parameter.name)
      symbols.define(parameter.name,
                     ObjectName{parameter.type, parameter.site, Linkage::None, parameter.storage, parameter.entity});
  const auto body = read_compound_statement(tokens, ctx, symbols, FunctionScopeInfo{result});
  if (!body) return std::unexpected(body.error());
  function.body = *body;
  return {};
}

} // namespace pepp::tc::c
