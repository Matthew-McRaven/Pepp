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
 * Portions of this file are derived from QBE under the MIT License.
 *
 * (c) 2015-2026 Quentin Carbonneaux <quentin@c9x.me>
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
#pragma once

#include <functional>
#include <vector>
#include "core/compile/ir_tac/analysis/base_offsets.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/integers.h"

namespace pepp::tc::tac {

class GlobalAliasAnalysis;

// Passes the base and offset of each operand escaping the function to the callback, even an integer or an address with
// an unknown base.
void for_each_escaping_address(const Function &fn, const BaseOffsets &offsets,
                               const std::function<void(const BaseOffset &)> &f);

// The bytes of memory starting at an address.
struct MemoryLocation {
  BaseOffset address;
  // In bytes.
  u64 size = 0;

  bool operator==(const MemoryLocation &) const = default;
};

// The overlap of two memory locations. MustAlias locations share a base and at least one byte, but may start at
// different addresses. MayAlias locations have different bases that may hold the same address.
enum class Aliasing : u8 { NoAlias, MayAlias, MustAlias };

struct AliasResult {
  Aliasing aliasing = Aliasing::NoAlias;
  // For MustAlias, the first address minus the second. Otherwise zero.
  i64 distance = 0;

  bool operator==(const AliasResult &) const = default;
};

// The escaped locals of a function, for comparing memory locations. A local is an Alloc result, a byval parameter or an
// aggregate call result. Any change to the function invalidates the analysis. Ignores the types of
// accesses (C23 6.5p7) and restrict (C23 6.7.3.1).
class AliasAnalysis {
public:
  // escapes() accepts non-SSA IL, but alias() needs SSA form. alias() tells internal data apart only if passed a
  // GlobalAliasAnalysis, built from the function's Module and outliving this analysis.
  AliasAnalysis(const Function &fn, const BaseOffsets &offsets, const DataLayout &layout,
                const GlobalAliasAnalysis *globals = nullptr);

  // Returns false only for an address based on an unescaped local. No call can write such a local, and a call reads it
  // only as a StructArgument. A Ret of an aggregate also reads it. Returns true for every symbol, even unescaped
  // internal data, since a call may write the data by name.
  bool escapes(const BaseOffset &address) const;
  // Offsets wrap at the pointer's width. Callers must compare only where each base holds one value (e.g., not across
  // iterations of a loop redefining a base).
  AliasResult alias(const MemoryLocation &first, const MemoryLocation &second) const;

private:
  enum class LocalState : u8 { NotLocal, Unescaped, Escaped };

  LocalState state_of(const BaseOffset &address) const;
  // Returns true for a constant address or a temporary base other than a local.
  bool is_unknown(const BaseOffset &address) const;
  // Returns true if the first base is internal data and the second cannot hold its address. The bases must differ.
  bool never_aliases(const BaseOffset &address, const BaseOffset &other) const;

  // Indexed by TmpID.
  std::vector<LocalState> _locals;
  const GlobalAliasAnalysis *_globals;
  u8 _pointer_bytes;
};

// Returns unescaped entry-block allocs of constant size without volatile access. Editing the block invalidates them.
std::vector<const Ins *> find_unescaped_allocs(const Function &fn, const BaseOffsets &offsets,
                                               const AliasAnalysis &aliases);

} // namespace pepp::tc::tac
