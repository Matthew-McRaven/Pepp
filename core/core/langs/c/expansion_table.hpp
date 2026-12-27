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

#include <variant>
#include <vector>
#include "core/compile/source/source_table.hpp"
#include "core/ds/opaque_handle.hpp"
#include "core/integers.h"
#include "core/langs/c/pp_ident.hpp"

namespace pepp::tc::c {

// Index of a macro expansion in an ExpansionTable. Zero means no expansion produced the token.
using ExpansionID = bts::OpaqueHandle<struct ExpansionTag, u32>;

// A macro invocation.
struct MacroExpansion {
  support::SourceLocation invocation_site;
  // The expansion producing the macro name. Zero marks an invocation read from source.
  ExpansionID parent;
  IdentID macro_name;
};

// The substitution of an argument for a parameter.
struct ArgumentExpansion {
  // The parameter's location in the replacement list.
  support::SourceLocation parameter_site;
  // The macro expansion receiving the argument.
  ExpansionID parent;
  IdentID parameter;
  // The argument token's expansion before substitution. Zero means the token had no expansion.
  ExpansionID prior_expansion;
};

using Expansion = std::variant<MacroExpansion, ArgumentExpansion>;

// The macro expansions kept after their tokens are freed, until clear().
class ExpansionTable {
public:
  ExpansionTable();
  ExpansionID add(const Expansion &expansion);
  const Expansion &at(ExpansionID id) const;
  // Returns the outermost call in the chain containing an expansion, or the expansion itself if it has no parent.
  ExpansionID root(ExpansionID id) const;
  void clear();

private:
  // Indexed by ID. Index 0 is unused.
  std::vector<Expansion> _entries;
};

} // namespace pepp::tc::c
