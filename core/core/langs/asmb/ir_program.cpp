/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include "core/langs/asmb/ir_program.hpp"
#include "core/compile/ir_machine/line/function.hpp"

namespace {
using namespace pepp::tc;

// Returns the program with each function node replaced by its lines.
std::vector<MachineIR *> flatten_functions(std::span<MachineIR *const> program) {
  std::vector<MachineIR *> ret;
  for (auto *line : program) {
    if (line->type() != MachineFunction::TYPE) ret.emplace_back(line);
    else ret.insert(ret.end(), line->children().begin(), line->children().end());
  }
  return ret;
}
} // namespace

std::vector<pepp::tc::MachineIR *> pepp::tc::asmb::formatted_lines(std::span<MachineIR *const> program) {
  using namespace bits;
  auto ret = flatten_functions(program);
  std::erase_if(ret, [](const MachineIR *line) { return any(line->line_flags & MachineIR::Flags::HiddenFromSource); });
  return ret;
}
