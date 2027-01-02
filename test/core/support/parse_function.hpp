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

#include <algorithm>
#include <catch/catch.hpp>
#include <string_view>
#include "core/compile/ir_tac/names.hpp"
#include "core/integers.h"
#include "core/langs/tac/parser.hpp"

// Parses text without errors into the Module.
inline void parse_module(std::string_view text, pepp::tc::tac::Module &module,
                         pepp::tc::support::SourceFileTable &sources) {
  pepp::tc::DiagnosticTable diag;
  pepp::tc::tac::parse(diag, module, sources, text);
  for (const auto &[where, diagnostic] : diag) UNSCOPED_INFO(where.physical_line() << ": " << diagnostic.message);
  REQUIRE(diag.count() == 0);
}

// Parses text holding one function without errors into the Module, and returns the function.
inline pepp::tc::tac::Function &parse_function(std::string_view text, pepp::tc::tac::Module &module,
                                               pepp::tc::support::SourceFileTable &sources) {
  parse_module(text, module, sources);
  REQUIRE(module.functions.size() == 1);
  return *module.functions[0];
}

// Returns the temporary printed as %name, and fails the test if there is none.
inline pepp::tc::tac::TmpID find_tmp(const pepp::tc::tac::Function &fn, const pepp::tc::tac::Module &module,
                                     std::string_view name) {
  const auto names = pepp::tc::tac::tmp_names(fn, module);
  const auto found = std::ranges::find(names, name);
  REQUIRE(found != names.end());
  return pepp::tc::tac::TmpID{static_cast<u32>(found - names.begin())};
}

// Returns the block printed as ^name, and fails the test if there is none.
inline pepp::tc::tac::Block *find_block(const pepp::tc::tac::Function &fn, const pepp::tc::tac::Module &module,
                                        std::string_view name) {
  const auto names = pepp::tc::tac::block_names(fn, module);
  const auto found = std::ranges::find(names, name);
  REQUIRE(found != names.end());
  return fn.blocks[found - names.begin()];
}
