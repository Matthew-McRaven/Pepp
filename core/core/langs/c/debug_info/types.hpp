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

#include <unordered_map>
#include "core/formats/dwarf/die_tree.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

// The type entries (DWARF 5 Chapter 5) of one compilation unit.
class TypeEntries {
public:
  TypeEntries(CompileContext &ctx, bts::DebugInfoTree &tree) : _ctx(ctx), _tree(tree) {}
  TypeEntries(const TypeEntries &) = delete;
  TypeEntries &operator=(const TypeEntries &) = delete;

  // Returns the type's entry, creating it on first use, or a falsey ID for unqualified void.
  bts::DebugInfoTreeID get_or_create_type(const QualifiedType &type);
  // Appends a DW_AT_type referring to the type's entry. Unqualified void gets none.
  void append_type(bts::DebugInfoTreeID entry, const QualifiedType &type);
  // Appends a DW_AT_name, unless the ID is falsey.
  void append_name(bts::DebugInfoTreeID entry, IdentID name);
  // Appends DW_AT_decl_file and DW_AT_decl_line, unless the site lacks a file or line.
  void append_coordinates(bts::DebugInfoTreeID entry, SourceSite site);
  // Appends the result's DW_AT_type, and DW_AT_prototyped if the function has a prototype.
  void append_function_type(bts::DebugInfoTreeID entry, const FunctionType &type);

private:
  // Call before creating the entry's referenced types, so that a recursive type finds this entry.
  bts::DebugInfoTreeID create_entry(const QualifiedType &type, bts::Tags tag);
  // Callers must pass the type with only its local qualifiers.
  bts::DebugInfoTreeID get_or_create_local_type(const QualifiedType &type);
  bts::DebugInfoTreeID create_qualified_type(const QualifiedType &type);
  bts::DebugInfoTreeID create_type(const BuiltinType *type);
  bts::DebugInfoTreeID create_type(const BitIntType *type);
  bts::DebugInfoTreeID create_type(const PointerType *type);
  bts::DebugInfoTreeID create_type(const ArrayType *type);
  bts::DebugInfoTreeID create_type(const FunctionType *type);
  bts::DebugInfoTreeID create_type(const RecordType *type);
  bts::DebugInfoTreeID create_type(const EnumType *type);
  bts::DebugInfoTreeID create_type(const TypedefType *type);
  void append_member(bts::DebugInfoTreeID record, const Member &member);

  CompileContext &_ctx;
  bts::DebugInfoTree &_tree;
  std::unordered_map<QualifiedType, bts::DebugInfoTreeID, TypeTable::AsWrittenHash, TypeTable::AsWrittenEqual> _entries;
};

} // namespace pepp::tc::c
