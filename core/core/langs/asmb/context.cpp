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

#include "core/langs/asmb/context.hpp"
#include <cstddef>
#include <fmt/format.h>
#include <stdexcept>
#include <string>
#include "core/compile/ir_machine/line/function.hpp"
#include "core/compile/symbol/entry.hpp"

namespace pepp::tc::asmb {

Context::Context() : Context(nullptr) {}
Context::Context(std::shared_ptr<MacroTable> macros)
    : _sources(_owned_sources.emplace()), _macros(macros ? std::move(macros) : std::make_shared<MacroTable>()) {}
Context::Context(support::SourceFileTable &sources) : _sources(sources) {}

support::SourceFileTable &Context::sources() noexcept { return _sources; }
const support::SourceFileTable &Context::sources() const noexcept { return _sources; }
support::LineDirectives &Context::line_directives() noexcept { return _line_directives; }
const support::LineDirectives &Context::line_directives() const noexcept { return _line_directives; }
std::unordered_map<u32, support::SourceFileID> &Context::files_by_number() noexcept { return _files_by_number; }
const std::unordered_map<u32, support::SourceFileID> &Context::files_by_number() const noexcept {
  return _files_by_number;
}
core::symbol::SymbolTable &Context::symbol_table() noexcept { return _symtab; }
const core::symbol::SymbolTable &Context::symbol_table() const noexcept { return _symtab; }
MacroTable &Context::macros() noexcept { return *_macros; }
MacroCounters &Context::macro_counters() noexcept { return _macro_counters; }
bts::ObjectArena &Context::arena() noexcept { return _arena; }

MachineFunction *Context::make_function(std::size_t first) {
  if (first > _lines.size()) throw std::logic_error("Context::make_function: first line is past the end");
  auto *function = make_line<MachineFunction>(_arena.copy_array(lines().subspan(first)));
  _lines.erase(_lines.begin() + static_cast<std::ptrdiff_t>(first), _lines.end());
  _lines.push_back(function);
  return function;
}

core::symbol::Entry *Context::local_symbol() {
  std::string name;
  do {
    name = fmt::format(".L{}", _next_local_number++);
  } while (_symtab.exists(name));
  return _symtab.define(name);
}

std::span<MachineIR *const> Context::lines() const noexcept { return _lines; }
void Context::append_line(MachineIR *line) { _lines.push_back(line); }

bool is_local_label(const core::symbol::Entry &entry) noexcept {
  return entry.binding == core::symbol::Binding::Local && entry.name.starts_with(".L");
}

} // namespace pepp::tc::asmb
