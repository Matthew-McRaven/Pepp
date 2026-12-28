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

#include <optional>
#include <span>
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/ast/initializer.hpp"
#include "core/langs/c/ast/specifiers.hpp"
#include "core/langs/c/ast/statement.hpp"
#include "core/langs/c/entity_id.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

// A parameter in a function declarator.
struct Parameter {
  // Zero for an unnamed parameter.
  IdentID name;
  // A pointer type replaces a declared array or function type (C23 6.7.6.3p6, p7).
  QualifiedType type;
  // The name. For an unnamed parameter, the first token.
  SourceSite site;
  // Zero for an unnamed parameter.
  EntityID entity{};
};

// The linkage of an identifier (C23 6.2.2p1).
enum class Linkage : u8 { None, Internal, External };

// The definition made by a declaration (C23 6.7p6, 6.9.2p2). Redeclarations keep the greatest enumerator.
enum class DefinitionKind : u8 { DeclarationOnly, TentativeDefinition, Definition };

// A declared object or function.
struct Declaration {
  IdentID name;
  QualifiedType type;
  StorageClass storage;
  // Depends on earlier declarations and 'constexpr' as well as the storage class.
  Linkage linkage = Linkage::None;
  SourceSite type_site;
  SourceSite name_site;
  // Empty for an object, and for a function declared through a typedef name.
  std::span<const Parameter> parameters;
  // Compatible redeclarations share one entity.
  EntityID entity{};
  // A Definition without an initializer default-initializes an object with static storage duration (C23 6.7.10p11).
  DefinitionKind definition = DefinitionKind::DeclarationOnly;
  // A function has Static duration.
  StorageDuration duration;
  // The function specifiers written in this declaration (C23 6.7.4p1).
  bool is_inline = false;
  bool is_noreturn = false;
  // Set by parse_translation_unit(), since a later declaration can make an inline definition external (C23 6.7.4p7).
  // next_declaration() leaves it false.
  bool is_inline_definition = false;
  // The strictest alignment specified by this declaration, in bytes, or 0 (C23 6.7.5p7).
  u8 alignment = 0;
  // Set only for an object declared with '='.
  std::optional<Initializer> initializer = std::nullopt;
  // Set only for a function definition that is accepted and closed by its '}'. The body omits failed block items.
  std::optional<CompoundStatement> body = std::nullopt;
};

struct TranslationUnit {
  // In source order. Full context reset invalidates the span.
  std::span<const Declaration> declarations;
  // The definitions implied by tentative ones, in order of first declaration (C23 6.9.2p2). Each lacks an initializer,
  // which means zero. Full context reset invalidates the span.
  std::span<const Declaration> tentative_definitions;
};

} // namespace pepp::tc::c
