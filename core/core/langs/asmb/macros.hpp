/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "core/compile/ir_machine/line/base.hpp"

namespace pepp::tc {
struct InlineMacroDefinition;
} // namespace pepp::tc

namespace pepp::tc::asmb {
class Context;

// Formats a listing's four columns, for comments around each expanded macro.
struct MacroComments {
  std::function<std::string(const std::string &, const std::string &, const std::string &, const std::string &)> columns;
  char comment_leader;
  std::string_view argument_separator;
  bool list_definition = false;
};
// Replace each macro instantiation and function node with its lines, and drop macro definitions unless listing them is
// requested. An instantiation's symbol goes on its own line before its lines. Leaves the program unchanged, except that
// each line of an expansion gets the location and DebugScope of its instantiation.
std::vector<MachineIR *> flatten_macros(Context &ctx, std::span<MachineIR *const> program,
                                        const std::optional<MacroComments> &comments = std::nullopt);
// Return each .MACRO in an unflattened program, in source order. After flattening, a definition inside an expansion
// has the location of the outermost instantiation.
std::vector<const InlineMacroDefinition *> defined_macros(std::span<MachineIR *const> program);

} // namespace pepp::tc::asmb
