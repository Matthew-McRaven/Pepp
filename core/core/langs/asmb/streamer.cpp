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
#include <utility>
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/ir_machine/attr_comment.hpp"
#include "core/compile/ir_machine/attr_symbol.hpp"
#include "core/compile/ir_machine/line_comment.hpp"
#include "core/compile/ir_machine/line_symbol.hpp"

namespace pepp::tc {

StreamerBase::StreamerBase(AsmbContext &ctx) : _ctx(ctx) {}

AsmbContext &StreamerBase::context() noexcept { return _ctx; }
const AsmbContext &StreamerBase::context() const noexcept { return _ctx; }

void StreamerBase::set_current_location(support::SourceLocation location) noexcept { _current_location = location; }
support::SourceLocation StreamerBase::current_location() const noexcept { return _current_location; }

SymbolLine *StreamerBase::append_label(core::symbol::Entry *symbol) {
  if (!symbol) throw std::logic_error("Streamer::append_label: null symbol");
  return allocate_line<SymbolLine>(SymbolDeclaration{symbol});
}

DotEquate *StreamerBase::append_equate(core::symbol::Entry *symbol, Operand operand) {
  if (!symbol) throw std::logic_error("Streamer::append_equate: null symbol");
  return allocate_line<DotEquate>(SymbolDeclaration{symbol}, Argument{operand});
}

DotSection *StreamerBase::append_section(std::string_view name, SectionFlags flags) {
  return allocate_line<DotSection>(Identifier(_ctx.arena().copy_text(name)), flags);
}

DotLiteral *StreamerBase::append_data(DotLiteral::Which which, Operand operand) {
  return allocate_line<DotLiteral>(which, Argument{operand});
}

CommentLine *StreamerBase::append_comment(std::string_view text) {
  return allocate_line<CommentLine>(Comment(_ctx.arena().copy_text(text)));
}

MachineIR *StreamerBase::append_line(MachineIR *line) {
  if (!line) throw std::logic_error("Streamer::append_line: null line");
  if (in_trial()) {
    if (const auto *sym = line->typed_attribute<SymbolDeclaration>();
        sym && (!sym->entry || !is_local_label(*sym->entry)))
      throw std::logic_error("Streamer::append_line: symbol is not a local label during trial");
  }
  _ctx.append_line(line);
  return line;
}

StreamerBase::Checkpoint::Checkpoint(StreamerBase &streamer)
    : _streamer(&streamer), _mark(streamer._ctx.mark()), _location(streamer._current_location) {
  if (streamer._in_trial) throw std::logic_error("Streamer::Checkpoint: trial already active");
  streamer._in_trial = true;
}

StreamerBase::Checkpoint::~Checkpoint() noexcept {
  if (_streamer) _streamer->_in_trial = false;
}

void StreamerBase::Checkpoint::commit() {
  if (!_streamer) throw std::logic_error("Streamer::Checkpoint::commit: checkpoint already closed");
  std::exchange(_streamer, nullptr)->_in_trial = false;
}

void StreamerBase::Checkpoint::rollback() {
  if (!_streamer) throw std::logic_error("Streamer::Checkpoint::rollback: checkpoint already closed");
  _streamer->_ctx.release(_mark);
  _streamer->_current_location = _location;
  std::exchange(_streamer, nullptr)->_in_trial = false;
}

bool StreamerBase::in_trial() const noexcept { return _in_trial; }

} // namespace pepp::tc
