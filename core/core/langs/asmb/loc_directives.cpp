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
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/function.hpp"
#include "core/langs/asmb/context.hpp"

namespace pepp::tc::asmb {

namespace {
class LocDirectiveInserter {
public:
  explicit LocDirectiveInserter(Context &ctx) : _ctx(ctx) {}
  void run(MachineFunction &function) {
    std::vector<MachineIR *> lines;
    for (auto *line : function.lines) {
      // A line has rows in the line table only if it or its expansion has object code.
      bool has_code = false;
      for_each_line({&line, 1}, [&](const MachineIR *part) { has_code |= part->object_code_size(0).value_or(0) != 0; });
      if (has_code) append_loc(line->location, lines);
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
    auto &files = _ctx.files_by_number();
    const auto it = std::ranges::find(files, file, [](const auto &entry) { return entry.second; });
    if (it != files.end()) return it->first;
    // Only this pass adds .file directives to a compiled assembly, so the next number is free.
    const auto number = static_cast<u32>(files.size()) + 1;
    files.emplace(number, file);
    const String name{_ctx.arena().copy_text(_ctx.sources().name(file))};
    lines.push_back(_ctx.make_line<FileDirective>(number, name));
    return number;
  }

  Context &_ctx;
  support::PresumedLocation _previous{};
};
} // namespace

void insert_loc_directives(Context &ctx) {
  LocDirectiveInserter inserter(ctx);
  for (auto *line : ctx.lines())
    if (line->type() == MachineFunction::TYPE) inserter.run(static_cast<MachineFunction &>(*line));
}

} // namespace pepp::tc::asmb
