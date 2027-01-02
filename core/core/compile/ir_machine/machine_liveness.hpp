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

#include <concepts>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>
#include "core/compile/ir_machine/machine_cfg.hpp"
#include "core/integers.h"

namespace pepp::tc {

// RegisterMask has a bit for each register, counting each status flag as a register.
template <typename Target>
concept LivenessTarget = ControlFlowTarget<Target> && requires(const typename Target::Line &line) {
  requires std::unsigned_integral<typename Target::RegisterMask>;
  // Must hold every register that the line may read. For a call, includes the registers that its calling convention
  // reads. Nothing is live after a return, so includes every register that its destination may read (e.g., the
  // return value registers and the callee-saved registers).
  { Target::registers_read(line) } -> std::same_as<typename Target::RegisterMask>;
  // Must hold only registers whose whole old value the line always replaces, since an extra bit lets a rule delete
  // a needed line. For a call, may also hold the caller-saved registers.
  { Target::registers_written(line) } -> std::same_as<typename Target::RegisterMask>;
};

// The registers live after each line of a function. Changing the lines invalidates live_after(index), and also
// live_after(line, next) if a register becomes live at a label.
template <LivenessTarget Target> class MachineLiveness {
public:
  using RegisterMask = typename Target::RegisterMask;
  static constexpr RegisterMask all_registers = std::numeric_limits<RegisterMask>::max();
  // The lines must be flattened and outlive the analysis.
  explicit MachineLiveness(std::span<MachineIR *const> lines);
  const MachineCFG &graph() const { return _graph; }
  RegisterMask live_after(std::size_t index) const;
  // Takes the registers live before the next line. Unlike live_after(index), lets a jump table branch go anywhere.
  RegisterMask live_after(const MachineIR &line, RegisterMask next) const;
  static RegisterMask live_before(const MachineIR &line, RegisterMask after);
  // Returns the first instruction at the label, or null if no block starts there.
  const typename Target::Line *find_first_instruction(const core::symbol::Entry *label) const;

private:
  RegisterMask live_out(u32 block) const;

  std::span<MachineIR *const> _lines;
  MachineCFG _graph;
  // Indexed by block.
  std::vector<RegisterMask> _live_in;
  // Indexed by position in the constructor's lines.
  std::vector<RegisterMask> _live_after;
};

template <LivenessTarget Target>
MachineLiveness<Target>::MachineLiveness(std::span<MachineIR *const> lines)
    : _lines(lines), _graph(MachineCFG::from_lines<Target>(lines)), _live_in(_graph.blocks().size()),
      _live_after(lines.size()) {
  const auto blocks = _graph.blocks();
  bool changed;
  do {
    changed = false;
    RegisterMask next = all_registers;
    u32 blocks_left = blocks.size();
    for (std::size_t i = lines.size(); i-- > 0;) {
      if (blocks_left > 0 && i == blocks[blocks_left - 1].lines.upper()) next = live_out(blocks_left - 1);
      _live_after[i] = next;
      next = live_before(*lines[i], next);
      if (blocks_left > 0 && i == blocks[blocks_left - 1].lines.lower()) {
        --blocks_left;
        changed |= next != _live_in[blocks_left];
        _live_in[blocks_left] = next;
      }
    }
  } while (changed);
}

template <LivenessTarget Target> typename Target::RegisterMask MachineLiveness<Target>::live_out(u32 block) const {
  RegisterMask ret = _graph.blocks()[block].has_unknown_successors ? all_registers : 0;
  for (const u32 successor : _graph.successors(block)) ret |= _live_in[successor];
  return ret;
}

template <LivenessTarget Target>
typename Target::RegisterMask MachineLiveness<Target>::live_after(std::size_t index) const {
  return _live_after.at(index);
}

template <LivenessTarget Target>
typename Target::RegisterMask MachineLiveness<Target>::live_after(const MachineIR &line, RegisterMask next) const {
  const auto *instruction = as_instruction<Target>(line);
  if (!instruction) return next;
  const LineControlFlow control = Target::control_flow(*instruction);
  if (control.flow == ControlFlow::FallThrough) return next;
  else if (control.flow == ControlFlow::Return) return 0;
  const auto block = _graph.find_block(control.branch_target);
  const RegisterMask taken = block ? _live_in[*block] : all_registers;
  return control.flow == ControlFlow::ConditionalBranch ? static_cast<RegisterMask>(next | taken) : taken;
}

template <LivenessTarget Target>
typename Target::RegisterMask MachineLiveness<Target>::live_before(const MachineIR &line, RegisterMask after) {
  const auto *instruction = as_instruction<Target>(line);
  if (!instruction) return takes_space(line) ? all_registers : after;
  return static_cast<RegisterMask>((after & ~Target::registers_written(*instruction)) |
                                   Target::registers_read(*instruction));
}

template <LivenessTarget Target>
const typename Target::Line *MachineLiveness<Target>::find_first_instruction(const core::symbol::Entry *label) const {
  const auto block = _graph.find_block(label);
  if (!block) return nullptr;
  const auto lines = _graph.blocks()[*block].lines;
  for (u32 i = lines.lower(); i <= lines.upper(); ++i)
    if (const auto *instruction = as_instruction<Target>(*_lines[i])) return instruction;
  throw std::logic_error("MachineLiveness: block has no instruction");
}

} // namespace pepp::tc
