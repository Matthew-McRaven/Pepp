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
#include <stdexcept>
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"

namespace pepp::tc::asmb {

StreamerBase::StreamerBase(Context &ctx) : _ctx(ctx) {}

Context &StreamerBase::context() noexcept { return _ctx; }
const Context &StreamerBase::context() const noexcept { return _ctx; }

void StreamerBase::set_current_location(const support::DebugLocation &location) noexcept {
  _current_location = location;
}
const support::DebugLocation &StreamerBase::current_location() const noexcept { return _current_location; }

SymbolLine *StreamerBase::append_label(core::symbol::Entry *symbol) {
  if (!symbol) throw std::logic_error("Streamer::append_label: null symbol");
  return allocate_line<SymbolLine>(SymbolDeclaration{symbol});
}

EquateDirective *StreamerBase::append_equate(core::symbol::Entry *symbol, Operand operand) {
  if (!symbol) throw std::logic_error("Streamer::append_equate: null symbol");
  return allocate_line<EquateDirective>(SymbolDeclaration{symbol}, Argument{operand});
}

SectionDirective *StreamerBase::append_section(std::string_view name, SectionFlags flags) {
  return allocate_line<SectionDirective>(Identifier(_ctx.arena().copy_text(name)), flags);
}

LiteralDirective *StreamerBase::append_data(LiteralDirective::Which which, Operand operand) {
  return allocate_line<LiteralDirective>(which, Argument{operand});
}

CommentLine *StreamerBase::append_comment(std::string_view text) {
  return allocate_line<CommentLine>(Comment(_ctx.arena().copy_text(text)));
}

MachineIR *StreamerBase::append_line(MachineIR *line) {
  if (!line) throw std::logic_error("Streamer::append_line: null line");
  _ctx.append_line(line);
  return line;
}

} // namespace pepp::tc::asmb
