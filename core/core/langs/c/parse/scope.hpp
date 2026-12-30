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

#include <deque>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>
#include "core/ds/scoped_map.hpp"
#include "core/integers.h"
#include "core/langs/c/entity_attribute.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/parse/ordinary_identifier.hpp"
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/type_table.hpp"

namespace pepp::tc::c {

// The type declared by a tag.
using TagType = std::variant<RecordType *, EnumType *>;

struct TagDecl {
  TagType type;
  // Where the tag is defined, or first declared if it has no definition.
  SourceSite site;
  // True while the parser reads the tag's member or enumerator list.
  bool being_defined = false;
  EntityAttribute deprecated = {};
};

// The declarations of one scope, detached from a ScopedSymbolTable.
struct ScopeDeclarations {
  std::vector<std::pair<IdentID, OrdinaryIdentifier>> ordinary;
  std::vector<std::pair<IdentID, TagDecl>> tags;
};

// A modifiable static object defined in an inline function with external linkage. The object violates C23 6.7.4p3 if
// the function's definition is still an inline definition at the end of the unit (C23 6.7.4p7).
struct InlineStatic {
  IdentID function;
  // Where the object's name is written.
  SourceSite site;
};

// An identifier with a variably modified type (C23 6.7.6p3). A jump may not enter its scope (C23 6.8.6.1p1, 6.8.4.2p2).
struct VariablyModifiedName {
  IdentID name;
  SourceSite site;
  // The variably modified name declared before this one and still in scope, or null.
  const VariablyModifiedName *previous = nullptr;
};

// The ordinary identifiers and tags visible at one point of a translation unit, in separate name spaces (C23 6.2.3p1).
class ScopedSymbolTable {
public:
  // Enter a scope in both name spaces.
  void push_scope();
  // Enter a scope holding a temporary entry that hides an outer declaration (C23 6.2.1p7). at_file_scope skips it.
  void push_hiding_scope();
  // An empty stack ignores the call.
  void pop_scope();
  // Must pair with push_hiding_scope, or at_file_scope miscounts.
  void pop_hiding_scope();
  // Returns true if the file scope is the innermost scope that is not a hiding scope (C23 6.2.1p4).
  bool at_file_scope() const;
  // Returns the identifiers and tags of the innermost scope, in no particular order. Requires a scope.
  ScopeDeclarations copy_innermost_scope() const;
  // Declare the copied identifiers and tags in the innermost scope, replacing earlier ones there. Requires a scope.
  void declare(const ScopeDeclarations &declarations);

  // Search from the innermost scope outward. Returns null for an undeclared name.
  const OrdinaryIdentifier *lookup(IdentID name) const;
  // Returns the name's declaration in the innermost scope, or null.
  const OrdinaryIdentifier *lookup_innermost(IdentID name) const;
  // Declare a name in the innermost scope, replacing an earlier declaration there. Also record a declaration with
  // linkage for lookup_external_scope. Requires a scope.
  void declare(IdentID name, const OrdinaryIdentifier &identifier);
  // Returns the name's latest declaration with linkage, even from a closed scope, or null.
  const OrdinaryIdentifier *lookup_external_scope(IdentID name) const;
  // Returns each name declared with linkage, ordered by the first such declaration.
  std::span<const IdentID> names_with_linkage() const;
  // Keep the candidate for report_inline_statics, past the scope of the function's body.
  void record_inline_static(const InlineStatic &candidate);
  // Returns the candidates in the order recorded.
  std::span<const InlineStatic> inline_statics() const;
  // C23 6.9p3 requires a definition of each function recorded.
  void record_internal_function_use(IdentID function);
  // Returns each use in the order recorded, so a function may appear twice.
  std::span<const IdentID> internal_function_uses() const;
  // Keep only the first uses, since C23 6.9p3 exempts some operands (e.g., of 'sizeof').
  void truncate_internal_function_uses(std::size_t count);

  // Returns the latest variably modified name still in scope, or null. The pointer stays valid after the scope closes.
  const VariablyModifiedName *innermost_variably_modified() const;

  // Search from the innermost scope outward. Returns null for an undeclared tag.
  const TagDecl *lookup_tag(IdentID name) const;
  // Returns the tag's declaration in the innermost scope, or null.
  const TagDecl *lookup_innermost_tag(IdentID name) const;
  // Declare a tag in the innermost scope, replacing an earlier declaration there. Requires a scope.
  void declare_tag(IdentID name, const TagDecl &tag);
  // Keeps an earlier attribute of the type. Callers must pass a structure, union or enumeration type.
  void set_nodiscard(TypeRef type, const EntityAttribute &nodiscard);
  // Returns the type's nodiscard attribute, or an unset one.
  EntityAttribute nodiscard_attribute_of(TypeRef type) const;

private:
  bts::ScopedMap<IdentID, OrdinaryIdentifier> _ordinary;
  bts::ScopedMap<IdentID, TagDecl> _tags;
  // Each name's latest declaration with linkage, kept after the scope closes.
  std::unordered_map<IdentID, OrdinaryIdentifier, bts::handle_hash<IdentID>> _external_scope;
  // The keys of _external_scope, in the order added.
  std::vector<IdentID> _names_with_linkage;
  std::vector<InlineStatic> _inline_statics;
  std::vector<IdentID> _internal_function_uses;
  std::deque<VariablyModifiedName> _variably_modified_names;
  // The latest variably modified name in scope in each open scope, outermost first. Null if there is none.
  std::vector<const VariablyModifiedName *> _innermost_variably_modified;
  std::unordered_map<TypeRef, EntityAttribute> _nodiscard_types;
  // Hiding scopes open now, excluded from the depth that at_file_scope reads.
  std::size_t _open_hiding_scopes = 0;
};

// A scope open for the lifetime of this guard (e.g., a block or function prototype scope, C23 6.2.1p4).
struct ParseScope {
  explicit ParseScope(ScopedSymbolTable &symbols) : symbols(symbols) { symbols.push_scope(); }
  ~ParseScope() { symbols.pop_scope(); }
  ParseScope(const ParseScope &) = delete;
  ParseScope &operator=(const ParseScope &) = delete;

  ScopedSymbolTable &symbols;
};

// A hiding scope open for the lifetime of this guard (e.g., an underspecified initializer).
struct HidingScope {
  explicit HidingScope(ScopedSymbolTable &symbols) : symbols(symbols) { symbols.push_hiding_scope(); }
  ~HidingScope() { symbols.pop_hiding_scope(); }
  HidingScope(const HidingScope &) = delete;
  HidingScope &operator=(const HidingScope &) = delete;

  ScopedSymbolTable &symbols;
};

// A 'switch' statement whose body is being read.
struct SwitchInfo {
  // The promoted type of the controlling expression (C23 6.8.4.2p5).
  TypeRef type;
  // The bits of each case value, converted to `type`.
  std::unordered_set<u64> case_values = {};
  bool has_default = false;
  // The latest variably modified name in scope at the 'switch', or null.
  const VariablyModifiedName *variably_modified = nullptr;
  // The number of case labels whose statements enclose the next token.
  u32 case_label_depth = 0;
  // The fallthrough declarations awaiting the next block item in execution order.
  std::vector<SourceSite> pending_fallthroughs = {};
};

// Every case label of a 'switch' may label the same statement, and C23 5.2.4.1p1 requires accepting 1023.
inline constexpr u32 max_case_label_depth = 1023;

// A 'goto' to check after the function body.
struct GotoLabel {
  Token name;
  // The latest variably modified name in scope at the 'goto', or null.
  const VariablyModifiedName *variably_modified = nullptr;
};

// The label names of one function body (C23 6.2.3p1).
struct LabelNames {
  // Maps each label to the latest variably modified name in scope there, or null.
  std::unordered_map<IdentID, const VariablyModifiedName *, bts::handle_hash<IdentID>> defined = {};
  // In source order.
  std::vector<GotoLabel> goto_labels = {};
};

// Returns true if the jump's target lies in the scope of an identifier with a variably modified type that is not in
// scope at the jump. Each argument is the latest such identifier in scope at that end of the jump, or null.
bool enters_variably_modified_scope(const VariablyModifiedName *jump, const VariablyModifiedName *target);

// The function, loops and switches enclosing the statements being read.
struct FunctionScopeInfo {
  // True where a 'break' may appear (C23 6.8.6.3p1).
  bool break_scope = false;
  // True where a 'continue' may appear (C23 6.8.6.2p1).
  bool continue_scope = false;
  // Null outside a 'switch' body.
  SwitchInfo *innermost_switch = nullptr;
  // Shared by every copy of this struct. Never null.
  LabelNames *label_names = nullptr;
  // The name of the enclosing 'inline' function with external linkage, else the default ID.
  IdentID inline_function = {};
};

} // namespace pepp::tc::c
