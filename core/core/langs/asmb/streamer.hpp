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

#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include "core/compile/ir_linear/attr_section.hpp"
#include "core/compile/ir_linear/line_base.hpp"
#include "core/compile/ir_linear/line_dot.hpp"
#include "core/compile/source/source_table.hpp"
#include "core/langs/asmb/context.hpp"
#include "core/langs/asmb/instruction.hpp"

namespace pepp::core::symbol {
class Entry;
}

namespace pepp::tc {

class StreamerBase {
public:
  explicit StreamerBase(AsmbContext &ctx);
  StreamerBase(const StreamerBase &) = delete;
  StreamerBase &operator=(const StreamerBase &) = delete;
  StreamerBase(StreamerBase &&) = delete;
  StreamerBase &operator=(StreamerBase &&) = delete;

  AsmbContext &context() noexcept;
  const AsmbContext &context() const noexcept;

  // Set the location stamped onto lines by later place_* calls.
  void set_current_location(support::SourceLocation location) noexcept;
  support::SourceLocation current_location() const noexcept;

  // Switch to the named section, creating it on first use. Throws std::logic_error if the existing flags differ.
  void switch_section(std::string_view name, SectionFlags flags);
  // Throws std::logic_error for a null symbol.
  void place_label(core::symbol::Entry *symbol);
  void place_data(DotLiteral::Which which, Operand operand);
  // Throws std::logic_error for a null symbol.
  void place_equate(core::symbol::Entry *symbol, Operand operand);
  void place_comment(std::string_view text);

protected:
  ~StreamerBase() = default;
  // Stamp the line with the current location and append it, opening default .text (rwx) on first use.
  void append_line(LinearIR *line);

private:
  AsmbContext &_ctx;
  std::optional<std::size_t> _active_section;
  support::SourceLocation _current_location;
};

// Writer placing assembler IR lines into an AsmbContext.
template <typename Instruction, typename Line = typename Instruction::Line> class Streamer : public StreamerBase {
public:
  using StreamerBase::StreamerBase;

  void place_instruction(Instruction instruction) {
    append_line(context().template make_line<Line>(std::move(instruction)));
  }
};

} // namespace pepp::tc
