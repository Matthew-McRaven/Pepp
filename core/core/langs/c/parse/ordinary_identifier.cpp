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

#include "core/langs/c/parse/ordinary_identifier.hpp"
#include <algorithm>
#include <expected>
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/parser_tokens.hpp"
#include "core/langs/c/parse/scope.hpp"
#include "core/langs/c/types/composite.hpp"

namespace pepp::tc::c {

namespace {

// Returns the typedef with the earlier TypedefType if both have the same type and the standard allows redefinition.
std::expected<OrdinaryIdentifier, ParseErrorCode> redefine_typedef(const TypedefName &previous, const TypedefName &next,
                                                                   CompileContext &ctx) {
  // A redefinition may not have a variably modified type (C23 6.7p3).
  if (is_variably_modified(next.type.type)) return std::unexpected(ParseErrorCode::VariablyModifiedTypedefRedefinition);
  else if (ctx.types().canonical_type(previous.type) != ctx.types().canonical_type(next.type))
    return std::unexpected(ParseErrorCode::ConflictingTypedef);
  else if (ctx.options().std < LangStandard::C11)
    return std::unexpected(ParseErrorCode::TypedefRedefinitionRequiresC11); // C11 6.7p3
  else
    return TypedefName{.type = previous.type,
                       .site = next.site,
                       .deprecated = previous.deprecated ? previous.deprecated : next.deprecated};
}

// Returns the entry for a redeclaration, or the error rejecting it.
// An object or function with linkage takes the composite of the two types (C23 6.2.7p4) and keeps the earlier entity.
// Reject a second definition (C23 6.9p3, p5), and different linkage, which C23 6.2.2p7 leaves undefined.
std::expected<OrdinaryIdentifier, ParseErrorCode> redeclare(const OrdinaryIdentifier &previous,
                                                            const OrdinaryIdentifier &next, CompileContext &ctx) {
  if (previous.index() != next.index()) return std::unexpected(ParseErrorCode::RedeclaredKind);
  else if (const auto *typedef_name = std::get_if<TypedefName>(&next))
    return redefine_typedef(std::get<TypedefName>(previous), *typedef_name, ctx);
  // C23 6.7p3 forbids declaring an identifier without linkage twice in a scope.
  else if (linkage_of(previous) == Linkage::None) return std::unexpected(ParseErrorCode::Redefinition);
  else if (const auto type = composite_type(type_of(previous), type_of(next), ctx.types(), ctx.builtin_types()); !type)
    return std::unexpected(ParseErrorCode::IncompatibleRedeclaration);
  else if (linkage_of(previous) != linkage_of(next)) return std::unexpected(ParseErrorCode::ConflictingLinkage);
  else if (const auto *object = std::get_if<ObjectName>(&next)) {
    const auto &earlier = std::get<ObjectName>(previous);
    // Declarations of one object must agree on 'thread_local' (C23 6.7.1p3).
    if (object->duration == StorageDuration::Thread && earlier.duration != StorageDuration::Thread)
      return std::unexpected(ParseErrorCode::ThreadLocalFollowsNonThreadLocal);
    else if (object->duration != StorageDuration::Thread && earlier.duration == StorageDuration::Thread)
      return std::unexpected(ParseErrorCode::NonThreadLocalFollowsThreadLocal);
    // Declarations with alignment specifiers must specify equivalent alignments (C23 6.7.5p8).
    else if (object->alignment && earlier.alignment && object->alignment != earlier.alignment)
      return std::unexpected(ParseErrorCode::AlignasMismatch);
    // A definition must specify any alignment that another declaration specifies (C23 6.7.5p8). Tentative definitions
    // together define one object (C23 6.9.2p2), so a specifier on any of them counts.
    else if ((!object->alignment && earlier.alignment &&
              (object->definition == DefinitionKind::Definition ||
               (object->definition == DefinitionKind::TentativeDefinition &&
                earlier.definition == DefinitionKind::DeclarationOnly))) ||
             (object->alignment && !earlier.alignment && earlier.definition == DefinitionKind::Definition))
      return std::unexpected(ParseErrorCode::AlignasMissingOnDefinition);
    else if (earlier.definition == DefinitionKind::Definition && object->definition == DefinitionKind::Definition)
      return std::unexpected(ParseErrorCode::Redefinition);
    else
      return ObjectName{.type = *type,
                        .site = object->site,
                        .linkage = object->linkage,
                        .storage = object->storage,
                        .entity = entity_of(previous),
                        .duration = object->duration,
                        .alignment = std::max(earlier.alignment, object->alignment),
                        .definition = std::max(earlier.definition, object->definition),
                        .named_constant = earlier.named_constant,
                        .type_as_written = object->type_as_written,
                        .deprecated = earlier.deprecated ? earlier.deprecated : object->deprecated};
  } else {
    const auto &function = std::get<FunctionName>(next);
    const auto &earlier = std::get<FunctionName>(previous);
    if (earlier.is_defined && function.is_defined) return std::unexpected(ParseErrorCode::Redefinition);
    else
      return FunctionName{.type = *type,
                          .site = function.site,
                          .linkage = function.linkage,
                          .entity = entity_of(previous),
                          .is_defined = earlier.is_defined || function.is_defined,
                          .is_inline = earlier.is_inline || function.is_inline,
                          .allows_inline_definition =
                              earlier.allows_inline_definition && function.allows_inline_definition,
                          .is_noreturn = earlier.is_noreturn || function.is_noreturn,
                          .deprecated = earlier.deprecated ? earlier.deprecated : function.deprecated,
                          .nodiscard = earlier.nodiscard ? earlier.nodiscard : function.nodiscard};
  }
}

} // namespace

QualifiedType type_of(const OrdinaryIdentifier &identifier) {
  return std::visit([](const auto &name) { return name.type; }, identifier);
}

SourceSite site_of(const OrdinaryIdentifier &identifier) {
  return std::visit([](const auto &name) { return name.site; }, identifier);
}

EntityAttribute deprecated_attribute_of(const OrdinaryIdentifier &identifier) {
  return std::visit([](const auto &name) { return name.deprecated; }, identifier);
}

Linkage linkage_of(const OrdinaryIdentifier &identifier) {
  if (const auto *object = std::get_if<ObjectName>(&identifier)) return object->linkage;
  else if (const auto *function = std::get_if<FunctionName>(&identifier)) return function->linkage;
  else return Linkage::None;
}

const OrdinaryIdentifier *lookup_with_linkage(const ScopedSymbolTable &symbols, IdentID name) {
  const auto *visible = symbols.lookup(name);
  return visible && linkage_of(*visible) != Linkage::None ? visible : nullptr;
}

EntityID entity_of(const OrdinaryIdentifier &identifier) {
  if (const auto *object = std::get_if<ObjectName>(&identifier)) return object->entity;
  else if (const auto *function = std::get_if<FunctionName>(&identifier)) return function->entity;
  else return {};
}

void declare_identifier(ScopedSymbolTable &symbols, const Token &name, const OrdinaryIdentifier &identifier,
                        CompileContext &ctx) {
  const auto *previous = symbols.lookup_innermost(name.ident_id());
  // Declarations of one name with linkage denote one entity, even in different scopes (C23 6.2.2p2).
  if (!previous && linkage_of(identifier) != Linkage::None) {
    previous = lookup_with_linkage(symbols, name.ident_id());
    if (!previous) previous = symbols.lookup_external_scope(name.ident_id());
  }
  const auto declared = previous ? redeclare(*previous, identifier, ctx) : identifier;
  if (!declared) throw error_at(declared.error(), name, site_of(*previous));
  symbols.define(name.ident_id(), *declared);
}

} // namespace pepp::tc::c
