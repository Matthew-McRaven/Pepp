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

#include <vector>
#include "core/compile/ir_ssa/analysis/base_offsets.hpp"
#include "core/compile/ir_ssa/function.hpp"
#include "core/integers.h"
#include "core/langs/c/data_layout.hpp"

namespace pepp::tc::ssa {

// The bytes of memory starting at an address, after LLVM's MemoryLocation.
struct MemoryLocation {
  BaseOffset address;
  // In bytes.
  u64 size = 0;

  bool operator==(const MemoryLocation &) const = default;
};

// The overlap of two memory locations. MustAlias locations share a base and at least one byte, even if their first
// bytes differ. MayAlias locations have different bases, which may hold the same address.
enum class Aliasing : u8 { NoAlias, MayAlias, MustAlias };

struct AliasResult {
  Aliasing aliasing = Aliasing::NoAlias;
  // For MustAlias, the first address minus the second. Otherwise zero.
  i64 distance = 0;

  bool operator==(const AliasResult &) const = default;
};

// The locals of a function which escape, for comparing memory locations. A local is an Alloc result or a byval
// parameter. It escapes if its address has any use other than addressing a load, store or blit, passing or returning an
// aggregate, or computing a known offset. Changing instructions, parameters or a jump, or adding or removing a block,
// invalidates the analysis.
class AliasAnalysis {
public:
  // Callers must pass a function in SSA form and offsets built from its current state.
  AliasAnalysis(const Function &fn, const BaseOffsets &offsets, const c::DataLayout &layout);

  // Returns false if the address is based on a local which does not escape. No call can write such a local, and a call
  // reads it only as a StructArgument. A Ret of an aggregate also reads it.
  bool escapes(const BaseOffset &address) const;
  // Returns how the locations overlap. Offsets wrap at the pointer's width. Callers must compare them only where each
  // base holds a single value (e.g., not across iterations of a loop which redefines a base).
  AliasResult alias(const MemoryLocation &first, const MemoryLocation &second) const;

private:
  enum class LocalState : u8 { NotLocal, Unescaped, Escaped };

  LocalState state_of(const BaseOffset &address) const;
  // Returns true for a temporary base which is not a local.
  bool is_unknown(const BaseOffset &address) const;

  // Indexed by TmpID.
  std::vector<LocalState> _locals;
  u8 _pointer_bytes;
};

} // namespace pepp::tc::ssa
