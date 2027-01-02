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

#include <string_view>
#include <utility>
#include "core/compile/ir_machine/attr/debug_scope.hpp"
#include "core/compile/ir_machine/line/base.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/operand.hpp"
#include "core/compile/ir_machine/section_flags.hpp"
#include "core/compile/source/debug_location.hpp"
#include "core/langs/asmb/context.hpp"

namespace pepp::core::symbol {
class Entry;
}

namespace pepp::tc {
struct CommentLine;
struct SymbolLine;
} // namespace pepp::tc

namespace pepp::tc::asmb {

class StreamerBase {
public:
  explicit StreamerBase(Context &ctx);
  StreamerBase(const StreamerBase &) = delete;
  StreamerBase &operator=(const StreamerBase &) = delete;
  StreamerBase(StreamerBase &&) = delete;
  StreamerBase &operator=(StreamerBase &&) = delete;

  Context &context() noexcept;
  const Context &context() const noexcept;

  // Set the location for lines made by append_* calls.
  void set_current_location(const support::DebugLocation &location) noexcept;
  const support::DebugLocation &current_location() const noexcept;

  // Throws std::logic_error if the symbol is null.
  SymbolLine *append_label(core::symbol::Entry *symbol);
  // Throws std::logic_error if the symbol is null.
  EquateDirective *append_equate(core::symbol::Entry *symbol, Operand operand);
  SectionDirective *append_section(std::string_view name, SectionFlags flags);
  LiteralDirective *append_data(LiteralDirective::Which which, Operand operand);
  CommentLine *append_comment(std::string_view text);
  // Append a line without stamping the current location. Throws std::logic_error if the line is null.
  MachineIR *append_line(MachineIR *line);
  // Allocate a Line in the context's arena, set the current location, and append it.
  template <typename Line, typename... Args> Line *allocate_line(Args &&...args) {
    auto *line = _ctx.make_line<Line>(std::forward<Args>(args)...);
    line->location = _current_location.source;
    if (_current_location.scope) line->template insert<DebugScope>(_ctx.arena(), _current_location.scope);
    append_line(static_cast<MachineIR *>(line));
    return line;
  }

private:
  Context &_ctx;
  support::DebugLocation _current_location;
};

// Writer producing assembler IR lines into a Context.
template <typename Instruction, typename Line = typename Instruction::Line> class Streamer : public StreamerBase {
public:
  using StreamerBase::StreamerBase;

  Line *append_instruction(Instruction instruction) { return allocate_line<Line>(std::move(instruction)); }
};

} // namespace pepp::tc::asmb
