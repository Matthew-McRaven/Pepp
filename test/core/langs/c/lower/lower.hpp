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
#include <catch/catch.hpp>
#include <string>
#include "../parse/parser.hpp"
#include "core/compile/ir_tac/module.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/langs/c/lower/lower.hpp"
#include "core/langs/tac/printer.hpp"

namespace c_lower_test {

using namespace c_parser_test;

// Lowers the source into the module, requires no errors, then resets the context.
inline void lower_source(CompileContext &ctx, std::string source, tac::Module &module) {
  lower_to_tac(ctx, parse_source(ctx, std::move(source)), module);
  REQUIRE_FALSE(ctx.has_errors());
  ctx.reset();
}

// Returns the text of the module without source locations.
inline std::string module_text(const tac::Module &module) {
  const support::SourceFileTable sources;
  return tac::to_string(module, sources, {.debug_info = false});
}

// Returns the text of the module's function at the index, without source locations.
inline std::string function_text(const tac::Module &module, std::size_t index) {
  const support::SourceFileTable sources;
  return tac::to_string(*module.functions[index], module, sources, {.debug_info = false});
}

} // namespace c_lower_test
