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
#include "core/ds/line_diff.hpp"
#include <algorithm>
#include <iterator>
#include <optional>
#include <stdexcept>
#include "fmt/format.h"

namespace pepp::bts {
namespace {

// Returns the lines of the text, without their '\n'.
std::vector<std::string_view> split_lines(std::string_view text) {
  std::vector<std::string_view> lines;
  while (!text.empty()) {
    const auto end = text.find('\n');
    lines.push_back(text.substr(0, end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
  }
  return lines;
}

// Returns the x of the furthest reaching path on diagonal k, or -1 if no path reaches it.
i64 x_on(std::span<const i64> furthest, i64 k) {
  const i64 d = static_cast<i64>(furthest.size()) - 1;
  if (k < -d || k > d) return -1;
  return furthest[(k + d) / 2];
}

// The point reached on a diagonal by one more edit, before following its snake.
struct Edit {
  i64 x = 0;
  // True for an insertion, which arrives from diagonal k + 1. A deletion arrives from diagonal k - 1.
  bool inserted = false;
};

// Returns the furthest point on diagonal k reached by one edit from the previous paths, or nullopt if every such
// edit leaves the graph. A tie goes to the insertion.
std::optional<Edit> next_edit(std::span<const i64> previous, i64 k, i64 old_size, i64 new_size) {
  i64 after_insert = x_on(previous, k + 1);
  if (after_insert - k > new_size) after_insert = -1;
  i64 after_delete = x_on(previous, k - 1);
  if (after_delete >= 0) ++after_delete;
  if (after_delete > old_size) after_delete = -1;

  if (after_insert < 0 && after_delete < 0) return std::nullopt;
  if (after_insert >= after_delete) return Edit{after_insert, true};
  return Edit{after_delete, false};
}

// Returns where the snake on diagonal k ends, starting from a point on it. A snake follows lines equal in both texts.
i64 follow_snake(i64 x, i64 k, std::span<const std::string_view> old_lines,
                 std::span<const std::string_view> new_lines) {
  const auto old_size = static_cast<i64>(old_lines.size());
  const auto new_size = static_cast<i64>(new_lines.size());
  while (x < old_size && x - k < new_size && old_lines[x] == new_lines[x - k]) ++x;
  return x;
}

// Returns the endpoints of the furthest reaching (D+1)-paths, given those of the D-paths. Entry (k + D + 1) / 2 holds
// the x on diagonal k = x - y, where x counts old lines and y new lines, or -1 if no path reaches the diagonal. The
// paper calls this array V.
std::vector<i64> next_furthest(std::span<const i64> previous, std::span<const std::string_view> old_lines,
                               std::span<const std::string_view> new_lines) {
  const auto d = static_cast<i64>(previous.size());
  const auto old_size = static_cast<i64>(old_lines.size());
  const auto new_size = static_cast<i64>(new_lines.size());
  std::vector<i64> furthest(previous.size() + 1, -1);
  for (i64 k = -d; k <= d; k += 2) {
    const auto edit = next_edit(previous, k, old_size, new_size);
    if (edit) furthest[(k + d) / 2] = follow_snake(edit->x, k, old_lines, new_lines);
  }
  return furthest;
}

// Returns the endpoints of the furthest reaching D-paths for each D, stopping at the first D whose paths reach the end
// of both texts.
std::vector<std::vector<i64>> search(std::span<const std::string_view> old_lines,
                                     std::span<const std::string_view> new_lines) {
  const auto old_size = static_cast<i64>(old_lines.size());
  const auto new_size = static_cast<i64>(new_lines.size());
  std::vector<std::vector<i64>> furthest{{follow_snake(0, 0, old_lines, new_lines)}};
  while (x_on(furthest.back(), old_size - new_size) != old_size)
    furthest.push_back(next_furthest(furthest.back(), old_lines, new_lines));
  return furthest;
}

// Returns one tag per line along the path ending the search, from the start of both texts.
std::vector<DiffTag> trace_path(std::span<const std::vector<i64>> furthest, i64 old_size, i64 new_size) {
  std::vector<DiffTag> tags;
  i64 x = old_size;
  i64 k = old_size - new_size;
  for (std::size_t d = furthest.size() - 1; d > 0; --d) {
    const auto edit = next_edit(furthest[d - 1], k, old_size, new_size);
    if (!edit) throw std::logic_error("LineDiff: the path leaves the edit graph");
    tags.insert(tags.end(), static_cast<std::size_t>(x - edit->x), DiffTag::Equal);
    tags.push_back(edit->inserted ? DiffTag::Insert : DiffTag::Delete);
    k += edit->inserted ? 1 : -1;
    x = x_on(furthest[d - 1], k);
  }
  tags.insert(tags.end(), static_cast<std::size_t>(x), DiffTag::Equal);
  std::ranges::reverse(tags);
  return tags;
}

// Groups the tags into opcodes, with each change's deletions before its insertions.
std::vector<DiffOpcode> to_opcodes(std::span<const DiffTag> tags) {
  std::vector<DiffOpcode> opcodes;
  u32 old_line = 0;
  u32 new_line = 0;
  while (!tags.empty()) {
    const bool equal = tags.front() == DiffTag::Equal;
    const auto end = std::ranges::find_if(tags, [&](DiffTag tag) { return (tag == DiffTag::Equal) != equal; });
    const auto lines = tags.first(static_cast<std::size_t>(end - tags.begin()));
    const auto deleted = static_cast<u32>(std::ranges::count(lines, DiffTag::Delete));
    const auto inserted = static_cast<u32>(std::ranges::count(lines, DiffTag::Insert));
    if (equal) opcodes.push_back({DiffTag::Equal, old_line, new_line, static_cast<u32>(lines.size())});
    if (deleted > 0) opcodes.push_back({DiffTag::Delete, old_line, new_line, deleted});
    if (inserted > 0) opcodes.push_back({DiffTag::Insert, old_line + deleted, new_line, inserted});
    old_line += static_cast<u32>(lines.size()) - inserted;
    new_line += static_cast<u32>(lines.size()) - deleted;
    tags = tags.subspan(lines.size());
  }
  return opcodes;
}

// Returns one past the last opcode of the hunk starting at a change. The hunk absorbs an equal opcode of at most twice
// the context lines when a change follows it.
std::size_t hunk_end(std::span<const DiffOpcode> opcodes, std::size_t first, u32 context) {
  std::size_t end = first + 1;
  while (end < opcodes.size() &&
         (opcodes[end].tag != DiffTag::Equal || (end + 1 < opcodes.size() && opcodes[end].count <= 2 * u64{context})))
    ++end;
  return end;
}

// Returns a hunk header's range of count lines from a 0-based start. Per the GNU diff manual ("Detailed Description of
// Unified Format"), a one-line range prints only its number, and an empty range prints the number of the line
// before it.
std::string unified_range(u32 start, u32 count) {
  if (count == 1) return fmt::format("{}", start + 1);
  if (count == 0) return fmt::format("{},0", start);
  return fmt::format("{},{}", start + 1, count);
}

// Appends each line after a prefix character.
void append_lines(std::string &out, char prefix, std::span<const std::string_view> lines) {
  for (const auto line : lines) fmt::format_to(std::back_inserter(out), "{}{}\n", prefix, line);
}

// A run of nearby changes and their surrounding context.
struct Hunk {
  // Indices into the opcodes. The end is one past the hunk.
  std::size_t first = 0;
  std::size_t end = 0;
  // 0-based line ranges, including context, with exclusive ends.
  u32 old_begin = 0;
  u32 old_end = 0;
  u32 new_begin = 0;
  u32 new_end = 0;
  // Counts of context lines before the first opcode and after the last.
  u32 leading = 0;
  u32 trailing = 0;
};

// Returns the hunk starting at a change.
Hunk find_hunk(std::span<const DiffOpcode> opcodes, std::size_t first, u32 context, u32 old_size, u32 new_size) {
  Hunk hunk{.first = first, .end = hunk_end(opcodes, first, context)};
  hunk.leading = first > 0 ? std::min(context, opcodes[first - 1].count) : 0;
  hunk.trailing = hunk.end < opcodes.size() ? std::min(context, opcodes[hunk.end].count) : 0;
  hunk.old_begin = opcodes[first].old_start - hunk.leading;
  hunk.new_begin = opcodes[first].new_start - hunk.leading;
  hunk.old_end = hunk.end < opcodes.size() ? opcodes[hunk.end].old_start + hunk.trailing : old_size;
  hunk.new_end = hunk.end < opcodes.size() ? opcodes[hunk.end].new_start + hunk.trailing : new_size;
  return hunk;
}

void append_hunk_header(std::string &out, const Hunk &hunk) {
  fmt::format_to(std::back_inserter(out), "@@ -{} +{} @@\n",
                 unified_range(hunk.old_begin, hunk.old_end - hunk.old_begin),
                 unified_range(hunk.new_begin, hunk.new_end - hunk.new_begin));
}

// Returns the hunks in order.
std::vector<Hunk> find_hunks(std::span<const DiffOpcode> opcodes, u32 context, std::size_t old_size,
                             std::size_t new_size) {
  std::vector<Hunk> hunks;
  std::size_t first = 0;
  while (first < opcodes.size()) {
    if (opcodes[first].tag == DiffTag::Equal) ++first;
    else {
      hunks.push_back(find_hunk(opcodes, first, context, static_cast<u32>(old_size), static_cast<u32>(new_size)));
      first = hunks.back().end;
    }
  }
  return hunks;
}

void append_unified_hunk(std::string &out, std::span<const DiffOpcode> opcodes, const Hunk &hunk,
                 std::span<const std::string_view> old_lines, std::span<const std::string_view> new_lines) {
  append_hunk_header(out, hunk);
  // Equal opcodes have the same lines in both texts, so read context from the old text.
  append_lines(out, ' ', old_lines.subspan(hunk.old_begin, hunk.leading));
  for (const DiffOpcode &opcode : opcodes.subspan(hunk.first, hunk.end - hunk.first)) {
    if (opcode.tag == DiffTag::Equal) append_lines(out, ' ', old_lines.subspan(opcode.old_start, opcode.count));
    else if (opcode.tag == DiffTag::Delete) append_lines(out, '-', old_lines.subspan(opcode.old_start, opcode.count));
    else append_lines(out, '+', new_lines.subspan(opcode.new_start, opcode.count));
  }
  append_lines(out, ' ', old_lines.subspan(hunk.old_end - hunk.trailing, hunk.trailing));
}

std::string column_text(std::string_view line, int width) {
  if (line.ends_with('\r')) line.remove_suffix(1);
  std::string expanded;
  if (line.contains('\t')) {
    for (char ch : line) {
      if (ch == '\t') expanded += "    ";
      else expanded += ch;
    }
    line = expanded;
  }
  if (fmt::formatted_size("{:.{}}", line, width) == line.size()) return std::string(line);
  return fmt::format("{:.{}}...", line, width - LineDiff::min_column_width);
}

void append_columns(std::string &out, std::span<const std::string_view> old_lines,
                    std::span<const std::string_view> new_lines, char paired_marker, int width) {
  for (std::size_t i = 0; i < std::max(old_lines.size(), new_lines.size()); ++i) {
    const auto left = i < old_lines.size() ? column_text(old_lines[i], width) : std::string{};
    const char marker = i >= old_lines.size() ? '>' : i >= new_lines.size() ? '<' : paired_marker;
    fmt::format_to(std::back_inserter(out), "{:<{}} {}", left, width, marker);
    if (i < new_lines.size()) {
      out += ' ';
      out += column_text(new_lines[i], width);
    }
    out += '\n';
  }
}

// Appends the opcodes in columns. Pair the lines of a deletion with those of a following insertion, as replacements.
void append_opcode_columns(std::string &out, std::span<const DiffOpcode> opcodes,
                           std::span<const std::string_view> old_lines, std::span<const std::string_view> new_lines,
                           int width) {
  std::size_t next = 0;
  while (next < opcodes.size()) {
    const auto &opcode = opcodes[next++];
    if (opcode.tag == DiffTag::Equal) {
      append_columns(out, old_lines.subspan(opcode.old_start, opcode.count),
                     new_lines.subspan(opcode.new_start, opcode.count), ' ', width);
    } else {
      const u32 deleted = opcode.tag == DiffTag::Delete ? opcode.count : 0;
      u32 inserted = opcode.tag == DiffTag::Insert ? opcode.count : 0;
      if (deleted && next < opcodes.size() && opcodes[next].tag == DiffTag::Insert) inserted = opcodes[next++].count;
      append_columns(out, old_lines.subspan(opcode.old_start, deleted), new_lines.subspan(opcode.new_start, inserted),
                     '|', width);
    }
  }
}

// Appends a unified header, then the hunk in columns.
void append_column_hunk(std::string &out, std::span<const DiffOpcode> opcodes, const Hunk &hunk,
                        std::span<const std::string_view> old_lines, std::span<const std::string_view> new_lines,
                        int width) {
  append_hunk_header(out, hunk);
  append_columns(out, old_lines.subspan(hunk.old_begin, hunk.leading), new_lines.subspan(hunk.new_begin, hunk.leading),
                 ' ', width);
  append_opcode_columns(out, opcodes.subspan(hunk.first, hunk.end - hunk.first), old_lines, new_lines, width);
  append_columns(out, old_lines.subspan(hunk.old_end - hunk.trailing, hunk.trailing),
                 new_lines.subspan(hunk.new_end - hunk.trailing, hunk.trailing), ' ', width);
}

} // namespace

LineDiff::LineDiff(std::string_view old_text, std::string_view new_text)
    : _old(split_lines(old_text)), _new(split_lines(new_text)) {
  const auto furthest = search(_old, _new);
  _opcodes = to_opcodes(trace_path(furthest, static_cast<i64>(_old.size()), static_cast<i64>(_new.size())));
}

std::string LineDiff::unified(u32 context) const {
  std::string out;
  for (const Hunk &hunk : find_hunks(_opcodes, context, _old.size(), _new.size()))
    append_unified_hunk(out, _opcodes, hunk, _old, _new);
  return out;
}

std::string LineDiff::side_by_side(int width, std::optional<u32> context) const {
  if (width < min_column_width) throw std::invalid_argument("LineDiff: a column needs room for an ellipsis");
  std::string out;
  if (!context) {
    append_opcode_columns(out, _opcodes, _old, _new, width);
  } else {
    for (const Hunk &hunk : find_hunks(_opcodes, *context, _old.size(), _new.size()))
      append_column_hunk(out, _opcodes, hunk, _old, _new, width);
  }
  return out;
}

} // namespace pepp::bts
