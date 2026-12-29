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

#include <span>
#include "core/langs/c/ast/statement.hpp"
#include "core/langs/c/lower/function_state.hpp"

namespace pepp::tc::c {

// A scope whose instructions and terminators take the location of a site, or none if the site has none.
class ApplyDebugLocation {
public:
  ApplyDebugLocation(FunctionState &state, SourceSite site);
  ~ApplyDebugLocation() { _builder.set_current_location(_previous); }
  ApplyDebugLocation(const ApplyDebugLocation &) = delete;
  ApplyDebugLocation &operator=(const ApplyDebugLocation &) = delete;

private:
  tac::Builder &_builder;
  tac::SourceLocationID _previous;
};

// A block (C23 6.8p3), with a DW_TAG_lexical_block (DWARF 5 3.5) if it declares a local.
class LexicalScope {
public:
  LexicalScope(FunctionState &state, std::span<const Statement> statements);
  ~LexicalScope();
  LexicalScope(const LexicalScope &) = delete;
  LexicalScope &operator=(const LexicalScope &) = delete;

private:
  // Null without a DW_TAG_lexical_block.
  DebugInfo *_debug_info = nullptr;
};

} // namespace pepp::tc::c
