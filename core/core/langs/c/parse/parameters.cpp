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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "core/langs/c/parse/parameters.hpp"
#include "core/langs/c/lex/token_enum.hpp"
#include "core/langs/c/parse/declarator.hpp"
#include "core/langs/c/parse/gnu_attribute.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"
#include "core/langs/c/parse/type_derivation.hpp"

namespace pepp::tc::c {

namespace {

// Consume one parameter declaration and declare any name in the innermost scope. Returns the adjusted parameter.
Parameter parse_parameter_declaration(ParserState &parser) {
  const SourceSite start = parser.tokens.peek();
  // The attributes appertain to the parameter (C23 6.7.6.3p12).
  const auto attributes = parse_attribute_specifier_sequence(parser.tokens, parser.ctx);
  report_misplaced_attributes(attributes, AttributeSubject::Object, parser.ctx);
  auto specifiers = parse_declaration_specifiers(parser);
  add_leading_attributes(specifiers, attributes);
  // A parameter is an object, so it takes no function specifier (C23 6.7.4p2).
  if (const auto error = function_specifier_error(specifiers)) throw *error;
  // Only a whole declaration may give an enumeration an underlying type without enumerators (C23 6.7.2.2p6).
  else if (declares_enum_without_enumerator_list(specifiers))
    throw ParseError{ParseErrorCode::EnumBaseInTypeSpecifier, specifiers.type_site};
  // Clang rejects an alignment specifier on a parameter, which C23 6.7.5p2 does not list.
  else if (specifiers.alignas_site) throw ParseError{ParseErrorCode::AlignasParameter, specifiers.alignas_site};
  // A parameter takes no storage class other than 'register' (C23 6.7.6.3p2).
  else if (const auto site =
               specifiers.storage.constexpr_site ? specifiers.storage.constexpr_site : specifiers.storage.auto_site)
    throw ParseError{ParseErrorCode::ParameterStorage, site};
  else if (const auto site = storage_site_of(specifiers);
           site && specifiers.storage.specifier != StorageSpecifier::Register)
    throw ParseError{ParseErrorCode::ParameterStorage, site};
  const auto storage = storage_class_of(specifiers.storage.specifier);
  const auto declarator = parse_declarator(parser, DeclaratorName::Optional);
  report_misplaced_attributes(declarator.attributes, AttributeSubject::Object, parser.ctx);
  auto entity_attributes = specifiers.attributes.entity;
  entity_attributes.merge(declarator.attributes.entity);
  entity_attributes.merge(parse_gnu_attributes(parser.tokens, parser.ctx).entity);
  const auto [type, variable_length_array] = derive_parameter_type(specifiers.type, declarator.chunks, parser.ctx);
  Parameter parameter{.type = type,
                      .site = start,
                      .variable_length_array = variable_length_array,
                      .typeof_operand = specifiers.typeof_operand};
  if (!declarator.name) return parameter;

  const Token &name = *declarator.name;
  // Parameters have no linkage, so C23 6.7p3 forbids declaring one twice in a scope.
  if (const auto *previous = parser.symbols.lookup_innermost(name.ident_id()))
    throw error_at(ParseErrorCode::DuplicateParameter, name, site_of(*previous));
  parameter.name = name.ident_id();
  parameter.site = name;
  parameter.entity = parser.ctx.next_entity_id();
  parser.symbols.declare(name.ident_id(), ObjectName{.type = parameter.type,
                                                     .site = name,
                                                     .linkage = Linkage::None,
                                                     .storage = storage,
                                                     .entity = parameter.entity,
                                                     .duration = StorageDuration::Automatic,
                                                     .deprecated = entity_attributes.deprecated});
  return parameter;
}

// Returns true for a list of one unnamed, unqualified void (C23 6.7.6.3p9, J.2).
bool is_sole_void(const ParameterList &list) {
  if (list.parameters.size() != 1 || list.prototype != Prototype::Fixed) return false;
  const auto &parameter = list.parameters.front();
  return !parameter.name && is_void(parameter.type.type) && parameter.type.qualifiers == TypeQualifiers{};
}

} // namespace

ParameterList parse_parameter_type_list(ParserState &parser) {
  ParameterList list;
  if (match(parser.tokens, Punct::RParen)) return list;
  const ParseScope scope(parser.symbols);
  const ParameterListScope parameter_list(parser);
  list.prototype = Prototype::Fixed;
  SourceSite void_site;
  do {
    // Before C23, a parameter must precede the ellipsis.
    if ((!list.parameters.empty() || parser.ctx.options().std >= LangStandard::C23) &&
        match(parser.tokens, Punct::Dot3))
      list.prototype = Prototype::Variadic;
    else {
      const SourceSite start = parser.tokens.peek();
      const auto parameter = parse_parameter_declaration(parser);
      if (!void_site && is_void(parameter.type.type)) void_site = start;
      list.parameters.push_back(parameter);
    }
  } while (list.prototype == Prototype::Fixed && match(parser.tokens, Punct::Comma));
  expect_punct(parser.tokens, Punct::RParen);
  if (is_sole_void(list)) list.parameters.clear();
  else if (void_site) throw ParseError{ParseErrorCode::VoidParameter, void_site};
  list.prototype_scope = parser.symbols.copy_innermost_scope();
  return list;
}

} // namespace pepp::tc::c
