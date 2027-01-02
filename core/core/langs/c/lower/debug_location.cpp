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

#include "core/langs/c/lower/debug_location.hpp"
#include <algorithm>
#include <variant>
#include "core/langs/c/ast/translation_unit.hpp"
#include "core/langs/c/debug_info/debug_info.hpp"

namespace pepp::tc::c {

namespace {
// Returns the start of the site or of its outermost macro invocation after #line, or {} without a file or for line 0.
support::SourceLocation debug_location(const SourceManager &sources, SourceSite site) {
  const support::SourceLocation location = sources.expansion_location(site);
  const auto [file, line] = sources.presumed_location(location);
  if (!file || line == 0) return {};
  return {file, support::Location{line - 1, location.span.lower().column}};
}

// In a block, only an object declared without 'extern' has no linkage (C23 6.2.2p6).
bool declares_local(const Statement &statement) {
  const auto *declared = std::get_if<DeclarationStatement>(&statement.node);
  return declared && std::ranges::contains(declared->declarations, Linkage::None, &Declaration::linkage);
}
} // namespace

ApplyDebugLocation::ApplyDebugLocation(FunctionState &state, SourceSite site)
    : _builder(state.builder), _previous(state.builder.current_location()) {
  const auto location = debug_location(state.module_state.ctx.locations(), site);
  const auto *debug_info = state.module_state.debug_info;
  if (location.file && debug_info) _builder.set_current_location({location, debug_info->current_scope()});
  else _builder.set_current_location(location);
}

LexicalScope::LexicalScope(FunctionState &state, std::span<const Statement> statements) {
  if (!state.module_state.debug_info || std::ranges::none_of(statements, declares_local)) return;
  _debug_info = state.module_state.debug_info;
  _debug_info->begin_lexical_block();
}

LexicalScope::~LexicalScope() {
  if (_debug_info) _debug_info->end_lexical_block();
}

} // namespace pepp::tc::c
