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

#include <expected>
#include <variant>
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

class CompileContext;

// The linkage of an identifier (C23 6.2.2p1).
enum class Linkage : u8 { None, Internal, External };

struct ObjectName {
  QualifiedType type;
  // Where the name was last declared.
  SourceSite site;
  // None for a parameter.
  Linkage linkage = Linkage::None;
};

struct TypedefName {
  QualifiedType type;
  // Where the name was last declared.
  SourceSite site;
};

struct FunctionName {
  QualifiedType type;
  // Where the name was last declared.
  SourceSite site;
  Linkage linkage = Linkage::None;
};

struct EnumerationConstantName {
  QualifiedType type;
  // Where the name is declared.
  SourceSite site;
  // The value's bit pattern. Bits above the width of the type are zero.
  u64 value;
};

// An ordinary identifier's declaration in one scope (C23 6.2.3).
using OrdinaryIdentifier = std::variant<ObjectName, TypedefName, FunctionName, EnumerationConstantName>;

// Returns where the identifier was last declared.
SourceSite site_of(const OrdinaryIdentifier &identifier);

// Returns the identifier's linkage, or None for a typedef name or enumeration constant.
Linkage linkage_of(const OrdinaryIdentifier &identifier);

// Returns the entry that replaces an earlier declaration in the same scope, or the reason the two conflict.
// An object or function with linkage takes the composite of the two types (C23 6.2.7p4). Reject declarations with
// different linkage (C23 6.2.2p7). Reject every redeclaration of an enumeration constant, so an enum redefinition must
// not declare its constants again (C23 6.7.2.2p13).
std::expected<OrdinaryIdentifier, ParseErrorCode> redeclare(const OrdinaryIdentifier &previous,
                                                            const OrdinaryIdentifier &next, CompileContext &ctx);

} // namespace pepp::tc::c
