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
#include <catch/catch.hpp>
#include "core/ds/line_diff.hpp"

TEST_CASE("LineDiff finds a shortest edit script", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  using namespace pepp::bts;
  // Figure 1 of Myers' paper: 5 edits turn ABCABBA into CBABAC, keeping 4 lines.
  const LineDiff diff("A\nB\nC\nA\nB\nB\nA\n", "C\nB\nA\nB\nA\nC\n");
  const auto opcodes = diff.opcodes();
  const auto lines_of = [&](DiffTag tag) {
    u32 lines = 0;
    for (const DiffOpcode &opcode : opcodes) lines += opcode.tag == tag ? opcode.count : 0;
    return lines;
  };
  CHECK(lines_of(DiffTag::Equal) == 4);
  CHECK(lines_of(DiffTag::Delete) == 3);
  CHECK(lines_of(DiffTag::Insert) == 2);
  for (std::size_t i = 1; i < opcodes.size(); ++i)
    CHECK_FALSE((opcodes[i - 1].tag == DiffTag::Insert && opcodes[i].tag == DiffTag::Delete));

  // A missing final newline does not change the lines.
  const LineDiff same("a\nb", "a\nb\n");
  CHECK(same.opcodes().size() == 1);
  CHECK(same.opcodes()[0] == DiffOpcode{DiffTag::Equal, 0, 0, 2});
  CHECK(same.unified().empty());
  CHECK(LineDiff("", "").opcodes().empty());
}

TEST_CASE("LineDiff formats edits", "[scope:core][scope:core.ds][kind:unit][arch:*]") {
  using namespace pepp::bts;
  CHECK(LineDiff("a\nb\nc\n", "a\nx\nc\n").unified(1) == "@@ -1,3 +1,3 @@\n a\n-b\n+x\n c\n");
  CHECK(LineDiff("", "a\nb\n").unified() == "@@ -0,0 +1,2 @@\n+a\n+b\n");
  CHECK(LineDiff("a\nb\nc\n", "a\nc\n").unified(0) == "@@ -2 +1,0 @@\n-b\n");

  // Five equal lines separate the changes, so a context of 1 splits them into two hunks, and a context of 3 joins them.
  const LineDiff two_changes("1\n2\n3\n4\n5\n6\n7\n8\n9\n", "1\nB\n3\n4\n5\n6\n7\nH\n9\n");
  CHECK(two_changes.unified(1) == "@@ -1,3 +1,3 @@\n 1\n-2\n+B\n 3\n"
                                  "@@ -7,3 +7,3 @@\n 7\n-8\n+H\n 9\n");
  CHECK(two_changes.unified(3) == "@@ -1,9 +1,9 @@\n 1\n-2\n+B\n 3\n 4\n 5\n 6\n 7\n-8\n+H\n 9\n");

  const LineDiff diff("keep\nold-long\ngone\nstable\nend\n", "keep\nnew-long\nstable\nadded\nend\n");
  CHECK(diff.side_by_side(6) == "keep     keep\n"
                               "old... | new...\n"
                               "gone   <\n"
                               "stable   stable\n"
                               "       > added\n"
                               "end      end\n");
  CHECK(LineDiff("界界界界", "\tgo").side_by_side(6) == "界...  |     go\n");
  CHECK(two_changes.side_by_side(3, 1) == "@@ -1,3 +1,3 @@\n1     1\n2   | B\n3     3\n"
                                          "@@ -7,3 +7,3 @@\n7     7\n8   | H\n9     9\n");
}
