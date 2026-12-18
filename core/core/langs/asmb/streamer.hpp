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

struct CommentLine;
struct SymbolLine;

class StreamerBase {
public:
  explicit StreamerBase(AsmbContext &ctx);
  StreamerBase(const StreamerBase &) = delete;
  StreamerBase &operator=(const StreamerBase &) = delete;
  StreamerBase(StreamerBase &&) = delete;
  StreamerBase &operator=(StreamerBase &&) = delete;

  AsmbContext &context() noexcept;
  const AsmbContext &context() const noexcept;

  // Set the location for lines made by append_* calls.
  void set_current_location(support::SourceLocation location) noexcept;
  support::SourceLocation current_location() const noexcept;

  // Throws std::logic_error if the symbol is null. During a trial, also throws if it is not a local label.
  SymbolLine *append_label(core::symbol::Entry *symbol);
  // Throws std::logic_error if the symbol is null. During a trial, also throws if it is not a local label.
  DotEquate *append_equate(core::symbol::Entry *symbol, Operand operand);
  DotSection *append_section(std::string_view name, SectionFlags flags);
  DotLiteral *append_data(DotLiteral::Which which, Operand operand);
  CommentLine *append_comment(std::string_view text);
  // Append a line without stamping the current location. Throws std::logic_error if the line is null. During a trial,
  // also throws if the line declares a non-local label.
  LinearIR *append_line(LinearIR *line);
  // Allocate a Line in the context's arena, set the current location, and append it.
  template <typename Line, typename... Args> Line *allocate_line(Args &&...args) {
    auto *line = _ctx.make_line<Line>(std::forward<Args>(args)...);
    line->location = _current_location;
    append_line(static_cast<LinearIR *>(line));
    return line;
  }

  class Checkpoint;
  bool in_trial() const noexcept;

protected:
  ~StreamerBase() = default;

private:
  AsmbContext &_ctx;
  support::SourceLocation _current_location;
  bool _in_trial = false;
};

// A trial closed by commit() or rollback(). Destroying an open trial commits it. The constructor throws
// std::logic_error if the writer is already in a trial.
class StreamerBase::Checkpoint {
public:
  explicit Checkpoint(StreamerBase &streamer);
  ~Checkpoint() noexcept;
  Checkpoint(const Checkpoint &) = delete;
  Checkpoint &operator=(const Checkpoint &) = delete;

  // Keep the trial's changes and close the checkpoint. Throws std::logic_error if the checkpoint is already closed.
  void commit();
  // Revert changes to lines, location, and arena state since the checkpoint was created. Throws std::logic_error if
  // this checkpoint is already closed.
  void rollback();

private:
  // Null once closed.
  StreamerBase *_streamer;
  AsmbContext::Mark _mark;
  support::SourceLocation _location;
};

// Writer producing assembler IR lines into an AsmbContext.
template <typename Instruction, typename Line = typename Instruction::Line> class Streamer : public StreamerBase {
public:
  using StreamerBase::StreamerBase;

  void append_instruction(Instruction instruction) { allocate_line<Line>(std::move(instruction)); }
};

} // namespace pepp::tc
