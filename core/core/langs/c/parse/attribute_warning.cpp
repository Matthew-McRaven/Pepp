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
#include "core/langs/c/parse/attribute_warning.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/diagnostic.hpp"
#include "core/langs/c/lex/standard_attribute.hpp"
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/parse/scope.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {

namespace {

// Warn about a value discarded from a source (e.g., "'f'", "type 'struct S'"), in GCC's wording.
void report_ignored_value(CompileContext &ctx, SourceSite site, std::string_view source,
                          const EntityAttribute &attribute) {
  const bool is_nodiscard = attribute.name == name_of(StandardAttribute::Nodiscard);
  report_diagnostic(ctx, site, Severity::Warning,
                    fmt::format("ignoring return value of {}{} declared with attribute '{}'{}", source,
                                is_nodiscard ? "," : "", attribute.name,
                                attribute.message.empty() ? "" : fmt::format(": \"{}\"", attribute.message)));
}

// Returns the identifier under the callee's conversions, '&' and '*', or null for any other callee.
const Expression *called_function(const Expression &callee) {
  const Expression &operand = ignore_parens(callee);
  if (const auto *conversion = std::get_if<Conversion>(&operand.node)) return called_function(*conversion->operand);
  else if (const auto *address = std::get_if<AddressOfExpression>(&operand.node))
    return called_function(*address->operand);
  else if (const auto *indirection = std::get_if<IndirectionExpression>(&operand.node))
    return called_function(*indirection->operand);
  else return std::holds_alternative<IdentifierReference>(operand.node) ? &operand : nullptr;
}

} // namespace

void report_deprecated_use(const ParserState &parser, const Token &name, const EntityAttribute &deprecated) {
  if (!deprecated || parser.in_deprecated_entity) return;
  report_diagnostic(
      parser.ctx, name, Severity::Warning,
      fmt::format("'{}' is deprecated{}{}", name.text, deprecated.message.empty() ? "" : ": ", deprecated.message));
}

void report_unused_result(const ParserState &parser, const Expression &expression) {
  const Expression &value = ignore_parens(expression);
  const auto *comma = std::get_if<CommaExpression>(&value.node);
  const auto *conversion = std::get_if<Conversion>(&value.node);
  const auto *call = std::get_if<CallExpression>(&value.node);
  // parse_expression reports the left operand.
  if (comma) return report_unused_result(parser, *comma->rhs);
  // A cast to any other type also discards the result.
  else if (conversion && !is_void(value.type.type)) return report_unused_result(parser, *conversion->operand);
  else if (!call) return;
  const Expression *reference = called_function(*call->callee);
  const IdentID name = reference ? std::get<IdentifierReference>(reference->node).name : IdentID{};
  const auto *identifier = name ? parser.symbols.lookup(name) : nullptr;
  const auto *function = identifier ? std::get_if<FunctionName>(identifier) : nullptr;
  if (function && function->nodiscard)
    report_ignored_value(parser.ctx, reference->site, fmt::format("'{}'", parser.ctx.idents().text(name)),
                         function->nodiscard);
  else if (const auto nodiscard = parser.symbols.nodiscard_attribute_of(value.type.type))
    report_ignored_value(
        parser.ctx, call->callee->site,
        fmt::format("type '{}'", to_string(TypeTable::canonical_type(value.type), parser.ctx.idents())), nodiscard);
}

} // namespace pepp::tc::c
