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
#include <type_traits>
#include <unordered_map>
#include <vector>
#include "core/compile/ir_machine/line_symbol.hpp"
#include "core/integers.h"

namespace pepp::tc {

enum class ControlFlow : u8 { FallThrough, ConditionalBranch, UnconditionalBranch, Return };

// RegisterMask has a bit for each register, counting each status flag as a register.
template <typename Target>
concept LivenessTarget =
    std::is_base_of_v<MachineIR, typename Target::Line> && std::unsigned_integral<typename Target::RegisterMask> &&
    requires(const typename Target::Line &line) {
      { Target::Line::TYPE } -> std::convertible_to<int>;
      // Must hold every register that the line may read. For a call, includes the registers that its calling convention
      // reads. Nothing is live after a return, so includes every register that its destination may read (e.g., the
      // return value registers and the callee-saved registers).
      { Target::registers_read(line) } -> std::same_as<typename Target::RegisterMask>;
      // Must hold only registers whose whole old value the line always replaces, since an extra bit lets a rule delete
      // a needed line. For a call, may also hold the caller-saved registers.
      { Target::registers_written(line) } -> std::same_as<typename Target::RegisterMask>;
      // Must return FallThrough for a call.
      { Target::control_flow(line) } -> std::same_as<ControlFlow>;
      // Must return null unless the branch always goes to the label itself (e.g., null for a jump through a table or to
      // a label plus an offset). MachineLiveness passes only branches.
      { Target::branch_target(line) } -> std::same_as<const core::symbol::Entry *>;
    };

// The registers live after each line of a function. Changing the lines invalidates live_after(index), and also
// live_after(line, next) if a register becomes live at a label.
template <LivenessTarget Target> class MachineLiveness {
public:
  using RegisterMask = typename Target::RegisterMask;
  explicit MachineLiveness(std::span<MachineIR *const> lines);
  RegisterMask live_after(std::size_t index) const;
  // Takes the registers live before the following line.
  RegisterMask live_after(const MachineIR &line, RegisterMask next) const;
  static RegisterMask live_before(const MachineIR &line, RegisterMask after);

private:
  static constexpr RegisterMask all_registers = std::numeric_limits<RegisterMask>::max();
  // Returns null if the line is not a Target::Line.
  static const typename Target::Line *as_instruction(const MachineIR &line);

  // Indexed by position in the constructor's lines.
  std::vector<RegisterMask> _live_after;
  // The index of each label's line.
  std::unordered_map<const core::symbol::Entry *, std::size_t> _labels;
};

template <LivenessTarget Target>
MachineLiveness<Target>::MachineLiveness(std::span<MachineIR *const> lines) : _live_after(lines.size()) {
  for (std::size_t i = 0; i < lines.size(); ++i)
    if (lines[i]->type() == SymbolLine::TYPE)
      _labels.emplace(static_cast<const SymbolLine *>(lines[i])->symbol.entry, i);
  bool changed;
  do {
    changed = false;
    RegisterMask next = all_registers;
    for (std::size_t i = lines.size(); i-- > 0;) {
      const RegisterMask after = live_after(*lines[i], next);
      changed |= after != _live_after[i];
      _live_after[i] = after;
      next = live_before(*lines[i], after);
    }
  } while (changed);
}

template <LivenessTarget Target>
const typename Target::Line *MachineLiveness<Target>::as_instruction(const MachineIR &line) {
  if (line.type() != Target::Line::TYPE) return nullptr;
  return static_cast<const typename Target::Line *>(&line);
}

template <LivenessTarget Target>
typename Target::RegisterMask MachineLiveness<Target>::live_after(std::size_t index) const {
  return _live_after.at(index);
}

template <LivenessTarget Target>
typename Target::RegisterMask MachineLiveness<Target>::live_after(const MachineIR &line, RegisterMask next) const {
  const auto *instruction = as_instruction(line);
  if (!instruction) return next;
  const ControlFlow flow = Target::control_flow(*instruction);
  if (flow == ControlFlow::FallThrough) return next;
  else if (flow == ControlFlow::Return) return 0;
  const auto label = _labels.find(Target::branch_target(*instruction));
  const RegisterMask taken = label == _labels.end() ? all_registers : _live_after[label->second];
  return flow == ControlFlow::ConditionalBranch ? static_cast<RegisterMask>(next | taken) : taken;
}

template <LivenessTarget Target>
typename Target::RegisterMask MachineLiveness<Target>::live_before(const MachineIR &line, RegisterMask after) {
  const auto *instruction = as_instruction(line);
  if (!instruction) return after;
  return static_cast<RegisterMask>((after & ~Target::registers_written(*instruction)) |
                                   Target::registers_read(*instruction));
}

} // namespace pepp::tc
