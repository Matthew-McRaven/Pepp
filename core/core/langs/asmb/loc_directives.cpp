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
#include "core/langs/asmb/loc_directives.hpp"
#include <algorithm>
#include <span>
#include <vector>
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/ir_machine/line_function.hpp"
#include "core/langs/asmb/context.hpp"

namespace pepp::tc::asmb {

namespace {
class LocDirectiveInserter {
public:
  explicit LocDirectiveInserter(Context &ctx) : _ctx(ctx) {}
  void run(MachineFunction &function) {
    std::vector<MachineIR *> lines;
    for (auto *line : function.lines) {
      // Only a line with object code has a row in the line table.
      if (line->object_code_size(0).value_or(0) != 0) append_loc(line->location, lines);
      lines.push_back(line);
    }
    function.lines = _ctx.arena().copy_array(std::span<MachineIR *const>(lines));
  }

private:
  // Appends nothing if the previous .loc already covers the location.
  void append_loc(const support::SourceLocation &location, std::vector<MachineIR *> &lines) {
    support::PresumedLocation next{location.file, location.physical_line()};
    // Line 0 ends the previous .loc, which would otherwise cover code without a source line.
    if (!next.file) next = {_previous.file, 0};
    if (!next.file || (next.file == _previous.file && next.line == _previous.line)) return;
    lines.push_back(_ctx.make_line<LocDirective>(file_number(next.file, lines), next.line));
    _previous = next;
  }
  // Returns the file's number. Appends a .file directive for a new file.
  u32 file_number(support::SourceFileID file, std::vector<MachineIR *> &lines) {
    const auto it = std::ranges::find(_files, file);
    const auto number = static_cast<u32>(it - _files.begin()) + 1;
    if (it != _files.end()) return number;
    _files.push_back(file);
    const String name{_ctx.arena().copy_text(_ctx.sources().name(file))};
    lines.push_back(_ctx.make_line<FileDirective>(number, Argument{name}));
    return number;
  }

  Context &_ctx;
  // A file's number is one more than its index.
  std::vector<support::SourceFileID> _files;
  support::PresumedLocation _previous{};
};
} // namespace

void insert_loc_directives(Context &ctx) {
  LocDirectiveInserter inserter(ctx);
  for (auto *line : ctx.lines())
    if (line->type() == MachineFunction::TYPE) inserter.run(static_cast<MachineFunction &>(*line));
}

} // namespace pepp::tc::asmb
