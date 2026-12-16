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

#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/types/composite.hpp"

namespace pepp::tc::c {

namespace {

// Returns the type that the identifier carries.
QualifiedType type_of(const OrdinaryIdentifier &identifier) {
  return std::visit([](const auto &name) { return name.type; }, identifier);
}

// Returns the typedef if it has the same type as the earlier one and the standard allows redefinition.
std::expected<OrdinaryIdentifier, ParseErrorCode> redefine_typedef(const TypedefName &previous, const TypedefName &next,
                                                                   CStd standard) {
  if (previous.type != next.type) return std::unexpected(ParseErrorCode::ConflictingTypedef);
  else if (standard < CStd::C11) return std::unexpected(ParseErrorCode::TypedefRedefinitionRequiresC11); // C11 6.7p3
  else return next;
}

} // namespace

SourceSite site_of(const OrdinaryIdentifier &identifier) {
  return std::visit([](const auto &name) { return name.site; }, identifier);
}

Linkage linkage_of(const OrdinaryIdentifier &identifier) {
  if (const auto *object = std::get_if<ObjectName>(&identifier)) return object->linkage;
  else if (const auto *function = std::get_if<FunctionName>(&identifier)) return function->linkage;
  else return Linkage::None;
}

std::expected<OrdinaryIdentifier, ParseErrorCode> redeclare(const OrdinaryIdentifier &previous,
                                                            const OrdinaryIdentifier &next, CompileContext &ctx) {
  if (previous.index() != next.index()) return std::unexpected(ParseErrorCode::RedeclaredKind);
  else if (std::holds_alternative<EnumerationConstantName>(next)) return std::unexpected(ParseErrorCode::Redefinition);
  else if (const auto *typedef_name = std::get_if<TypedefName>(&next))
    return redefine_typedef(std::get<TypedefName>(previous), *typedef_name, ctx.options().std);
  else if (const auto type = composite_type(type_of(previous), type_of(next), ctx.types(), ctx.builtin_types()); !type)
    return std::unexpected(ParseErrorCode::IncompatibleRedeclaration);
  else if (linkage_of(previous) != linkage_of(next)) return std::unexpected(ParseErrorCode::ConflictingLinkage);
  else if (std::holds_alternative<ObjectName>(next)) return ObjectName{*type, site_of(next), linkage_of(next)};
  else return FunctionName{*type, site_of(next), linkage_of(next)};
}

} // namespace pepp::tc::c
