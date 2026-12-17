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
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

class CompileContext;
class ScopedSymbolTable;

// The linkage of an identifier (C23 6.2.2p1).
enum class Linkage : u8 { None, Internal, External };

struct ObjectName {
  QualifiedType type;
  // Where the name was last declared.
  SourceSite site;
  // None for a parameter.
  Linkage linkage = Linkage::None;
  StorageClass storage = StorageClass::None;
  EntityID entity{};
  bool is_thread_local = false;
  // The alignment specified by the entity's declarations so far, in bytes, or 0 (C23 6.7.5p8).
  u8 alignment = 0;
  // The greatest DefinitionKind among the entity's declarations so far.
  DefinitionKind definition = DefinitionKind::DeclarationOnly;
  // Null unless the object is 'constexpr' and the parser has accepted its initializer. Owned by the long arena.
  const NamedConstant *named_constant = nullptr;
  // True for the temporary entry hiding an underspecified identifier from its initializer (C23 6.2.1p7). Its type is
  // unset.
  bool in_own_initializer = false;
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
  EntityID entity{};
  // True once a declaration has a function body.
  bool is_defined = false;
  // True once a declaration has 'inline'.
  bool is_inline = false;
  // True while every file-scope declaration has 'inline' without 'extern' (C23 6.7.4p7).
  bool allows_inline_definition = false;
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

// Returns the name's visible declaration if it has linkage, otherwise null.
const OrdinaryIdentifier *lookup_with_linkage(const ScopedSymbolTable &symbols, IdentID name);

// Returns the storage duration of an object, or Static for a function. Callers must pass an object or function.
StorageDuration storage_duration_of(const OrdinaryIdentifier &identifier);

// Returns the entity of an object or function, or zero for a typedef name or enumeration constant.
EntityID entity_of(const OrdinaryIdentifier &identifier);

// Declare an ordinary identifier in the innermost scope, or return why it conflicts with an earlier declaration. If a
// name with linkage is new to the scope, compare it with a visible declaration that has linkage, else with the latest
// one from a closed scope. Callers must open a scope first.
std::expected<void, ParseError> declare_identifier(ScopedSymbolTable &symbols, const Token &name,
                                                   const OrdinaryIdentifier &identifier, CompileContext &ctx);

} // namespace pepp::tc::c
