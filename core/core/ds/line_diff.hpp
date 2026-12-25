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
#include <string>
#include <string_view>
#include <vector>
#include "core/integers.h"

namespace pepp::bts {

enum class DiffTag : u8 { Equal, Delete, Insert };

// Consecutive lines kept, deleted or inserted by a diff, as in Python difflib's opcodes, with a delete and an insert
// in place of replace. Starts are 0-based line indices.
struct DiffOpcode {
  DiffTag tag = DiffTag::Equal;
  u32 old_start = 0;
  u32 new_start = 0;
  u32 count = 0;

  bool operator==(const DiffOpcode &) const = default;
};

// The shortest edit script between the lines of two texts, found by the greedy forward search of:
// E. W. Myers, "An O(ND) Difference Algorithm and Its Variations", Algorithmica 1 (1986), section 3.
// The search takes O((N+M)D), where D is the number of deleted lines and N/M are input sizes.  It needs O(D^2) memory.
// For large texts with many differences, replace the search with the linear-space refinement of the paper's section 4,
// as implemented in gnulib's diffseq.h and 3rd-party/zstd/contrib/match_finders/zstd_edist.c. The texts must outlive
// the diff.
class LineDiff {
public:
  // A final '\n' ends the last line of a text instead of starting an empty one.
  LineDiff(std::string_view old_text, std::string_view new_text);

  // Returns the opcodes of the edit script in order, each starting where the previous opcode ended in both texts. Each
  // change lists its deletions before its insertions.
  std::span<const DiffOpcode> opcodes() const noexcept { return _opcodes; }
  static constexpr u32 default_context = 3;
  // Returns the hunks of a unified diff with the given number of context lines, without file headers, or an empty
  // string if the texts have the same lines.
  std::string unified(u32 context = default_context) const;

  static constexpr int min_column_width = 3; // The width of "...".
  static constexpr int default_column_width = 60;
  // Aligns old and new lines and marks replacements (|), deletions (<) and insertions (>).
  // The width counts display columns, including any ellipsis. A tab occupies four columns.
  // A trailing carriage return occupies no column. Given a context, returns only the hunks that unified() would with
  // that many lines, each under its "@@" header, or an empty string if the texts have the same lines. Otherwise returns
  // every line.
  std::string side_by_side(int width = default_column_width, std::optional<u32> context = std::nullopt) const;

private:
  std::vector<std::string_view> _old;
  std::vector<std::string_view> _new;
  std::vector<DiffOpcode> _opcodes;
};

} // namespace pepp::bts
