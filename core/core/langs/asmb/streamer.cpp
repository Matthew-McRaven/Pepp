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

#include "core/langs/asmb/streamer.hpp"
#include <algorithm>
#include <stdexcept>
#include <string>
#include "core/compile/ir_linear/attr_argument.hpp"
#include "core/compile/ir_linear/attr_comment.hpp"
#include "core/compile/ir_linear/attr_symbol.hpp"
#include "core/compile/ir_linear/line_comment.hpp"
#include "core/compile/ir_linear/line_symbol.hpp"

namespace pepp::tc {

StreamerBase::StreamerBase(AsmbContext &ctx) : _ctx(ctx) {}

AsmbContext &StreamerBase::context() noexcept { return _ctx; }
const AsmbContext &StreamerBase::context() const noexcept { return _ctx; }

void StreamerBase::set_current_location(support::SourceLocation location) noexcept { _current_location = location; }
support::SourceLocation StreamerBase::current_location() const noexcept { return _current_location; }

void StreamerBase::switch_section(std::string_view name, SectionFlags flags) {
  auto &sections = _ctx.sections();
  const auto it = std::ranges::find_if(sections, [name](const auto &section) { return section.first.name == name; });
  if (it != sections.end()) {
    if (it->first.flags != flags) throw std::logic_error("Streamer::switch_section: section flags mismatch");
    _active_section = static_cast<std::size_t>(it - sections.begin());
    return;
  }
  const auto section_index = static_cast<u16>(SectionDescriptor::section_base_index + sections.size());
  sections.emplace_back(SectionDescriptor{.name = std::string(name), .flags = flags, .section_index = section_index},
                        IRProgram{});
  _active_section = sections.size() - 1;
}

void StreamerBase::place_label(core::symbol::Entry *symbol) {
  if (!symbol) throw std::logic_error("Streamer::place_label: null symbol");
  append_line(_ctx.make_line<SymbolLine>(SymbolDeclaration{symbol}));
}

void StreamerBase::place_data(DotLiteral::Which which, Operand operand) {
  append_line(_ctx.make_line<DotLiteral>(which, Argument{operand}));
}

void StreamerBase::place_equate(core::symbol::Entry *symbol, Operand operand) {
  if (!symbol) throw std::logic_error("Streamer::place_equate: null symbol");
  append_line(_ctx.make_line<DotEquate>(SymbolDeclaration{symbol}, Argument{operand}));
}

void StreamerBase::place_comment(std::string_view text) {
  const auto copied = _ctx.arena().copy_text(text);
  append_line(_ctx.make_line<CommentLine>(Comment(copied)));
}

void StreamerBase::append_line(LinearIR *line) {
  if (!_active_section) switch_section(default_descriptor.name, default_descriptor.flags);
  line->location = _current_location;
  _ctx.sections()[*_active_section].second.push_back(line);
}

} // namespace pepp::tc
