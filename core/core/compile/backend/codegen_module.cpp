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
#include "core/compile/backend/codegen_module.hpp"
#include <fmt/format.h>
#include <stdexcept>
#include "core/compile/backend/static_data.hpp"

namespace pepp::tc::backend {

void set_current_location(asmb::StreamerBase &streamer, const tac::Function &fn, tac::SourceLocationID id) {
  if (const auto *location = fn.find_location(id, streamer.context().sources()))
    streamer.set_current_location(*location);
  else streamer.set_current_location(streamer.current_location().source);
}

void append_module(DiagnosticTable &diagnostics, const tac::Module &module, asmb::StreamerBase &streamer,
                   const std::function<void(tac::Function &)> &codegen_function) {
  // Catch only std::runtime_error, since std::logic_error marks a bug in the compiler.
  for (const auto &fn : module.functions) {
    if (tac::is_declaration_for_linker(fn->linkage)) continue;
    try {
      codegen_function(*fn);
    } catch (const std::runtime_error &error) {
      diagnostics.add_message(streamer.current_location().source,
                              fmt::format("in function '{}': {}", module.names.text(fn->name), error.what()),
                              Severity::Error);
      streamer.set_current_location({});
    }
  }
  try {
    append_data(module, streamer);
  } catch (const std::runtime_error &error) {
    diagnostics.add_message(support::SourceLocation{}, error.what(), Severity::Error);
  }
}

} // namespace pepp::tc::backend
