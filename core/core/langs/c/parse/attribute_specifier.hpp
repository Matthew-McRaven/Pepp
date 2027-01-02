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
#pragma once

#include <array>
#include "core/langs/c/entity_attribute.hpp"
#include "core/langs/c/lex/standard_attribute.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

// What an attribute appertains to (C23 6.7.12p3).
enum class AttributeSubject : u8 {
  Function,
  // A variable or a parameter.
  Object,
  TypedefName,
  Member,
  Enumerator,
  // A structure, union or enumeration declared without its members or enumerators.
  Tag,
  TagDefinition,
  // A type specifier or declarator giving a function type.
  FunctionType,
  OtherType,
  Label,
  Statement,
  // An attribute declaration inside a switch statement.
  SwitchAttributeDeclaration,
  AttributeDeclaration,
};

struct AttributeSpecifiers {
  // The first '[' or '__attribute__'. Unset without an attribute specifier.
  SourceSite site;
  // Indexed by StandardAttribute. The site of the attribute's first use, or unset. fallthrough is the only GNU
  // attribute setting one.
  std::array<SourceSite, standard_attributes.size()> attribute_sites;
  // Set by standard and GNU attributes alike.
  EntityAttributes entity;

  bool contains(StandardAttribute attribute) const {
    return static_cast<bool>(attribute_sites[static_cast<std::size_t>(attribute)]);
  }
  void add(StandardAttribute attribute, SourceSite use) {
    auto &first = attribute_sites[static_cast<std::size_t>(attribute)];
    if (!first) first = use;
  }
  // Callers must pass the attributes in source order, since the first site and message win.
  void merge(const AttributeSpecifiers &later) {
    if (!site) site = later.site;
    for (std::size_t i = 0; i < attribute_sites.size(); ++i)
      if (later.attribute_sites[i]) add(static_cast<StandardAttribute>(i), later.attribute_sites[i]);
    entity.merge(later.entity);
  }
};

// Returns true if the next tokens are '[' '['. Consumes nothing.
bool starts_attribute_specifier(Tokens &tokens);

// [<attribute-specifier-sequence>] (C23 6.7.12.1)
// Returns the standard attributes. Warns about an unknown attribute, and treats a gnu:: attribute as
// parse_gnu_attributes does.
AttributeSpecifiers parse_attribute_specifier_sequence(Tokens &tokens, CompileContext &ctx);

// Warn about each attribute that may not appertain to the subject (C23 6.7.12p3).
void report_misplaced_attributes(const AttributeSpecifiers &attributes, AttributeSubject subject, CompileContext &ctx);

} // namespace pepp::tc::c
