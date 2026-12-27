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
#include "core/compile/ir_machine/line_function.hpp"
#include "core/compile/symbol/entry.hpp"

namespace pepp::tc {

AsmbContext::AsmbContext() : AsmbContext(nullptr) {}
AsmbContext::AsmbContext(std::shared_ptr<MacroRegistry> macros)
    : _sources(_owned_sources.emplace()), _macros(macros ? std::move(macros) : std::make_shared<MacroRegistry>()) {}
AsmbContext::AsmbContext(support::SourceFileTable &sources) : _sources(sources) {}

support::SourceFileTable &AsmbContext::sources() noexcept { return _sources; }
const support::SourceFileTable &AsmbContext::sources() const noexcept { return _sources; }
support::LineTable &AsmbContext::line_directives() noexcept { return _line_directives; }
const support::LineTable &AsmbContext::line_directives() const noexcept { return _line_directives; }
std::shared_ptr<core::symbol::LeafTable> AsmbContext::symbol_table() noexcept { return _symtab; }
std::shared_ptr<const core::symbol::LeafTable> AsmbContext::symbol_table() const noexcept { return _symtab; }
std::shared_ptr<MacroRegistry> AsmbContext::macros() noexcept { return _macros; }
bts::ObjectArena &AsmbContext::arena() noexcept { return _arena; }

MachineFunction *AsmbContext::make_function(std::size_t first) {
  if (first > _lines.size()) throw std::logic_error("AsmbContext::make_function: first line is past the end");
  auto *function = make_line<MachineFunction>(_arena.copy_array(lines().subspan(first)));
  _lines.erase(_lines.begin() + static_cast<std::ptrdiff_t>(first), _lines.end());
  _lines.push_back(function);
  return function;
}

core::symbol::Entry *AsmbContext::local_symbol() {
  std::string name;
  do {
    name = fmt::format(".L{}", _next_local_number++);
  } while (_symtab->exists(name));
  return _symtab->define(name).get();
}

std::span<MachineIR *const> AsmbContext::lines() const noexcept { return _lines; }
void AsmbContext::append_line(MachineIR *line) { _lines.push_back(line); }

AsmbContext::Mark AsmbContext::mark() const noexcept { return {.arena = _arena.mark(), .line_count = _lines.size()}; }

void AsmbContext::release(const Mark &mark) {
  if (_arena.mark() < mark.arena || _lines.size() < mark.line_count)
    throw std::logic_error("AsmbContext::release: the mark was already freed");
  _lines.erase(_lines.begin() + static_cast<std::ptrdiff_t>(mark.line_count), _lines.end());
  _arena.release(mark.arena);
}

bool is_local_label(const core::symbol::Entry &entry) noexcept {
  return entry.binding == core::symbol::Binding::Local && entry.name.starts_with(".L");
}

} // namespace pepp::tc
