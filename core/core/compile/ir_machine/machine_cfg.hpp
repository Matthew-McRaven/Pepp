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
#include <optional>
#include <span>
#include <type_traits>
#include <unordered_map>
#include <vector>
#include "core/compile/ir_machine/line/base.hpp"
#include "core/compile/ir_machine/operand.hpp"
#include "core/ds/ragged_array.hpp"
#include "core/integers.h"
#include "core/math/geom/interval.hpp"

namespace pepp::tc {

enum class ControlFlow : u8 { FallThrough, ConditionalBranch, UnconditionalBranch, Return };

constexpr bool is_branch(ControlFlow flow) {
  return flow == ControlFlow::ConditionalBranch || flow == ControlFlow::UnconditionalBranch;
}

// Returns true if the line occupies or may skip addresses.
bool takes_space(const MachineIR &line);

// Both labels must be null unless the line is a branch.
struct LineControlFlow {
  // Must be FallThrough for a call.
  ControlFlow flow = ControlFlow::FallThrough;
  asmb::Operand operand;
  // The label of a direct branch, or null (e.g., for a label plus an offset).
  const core::symbol::Entry *branch_target = nullptr;
  // The label of the jump table read by the branch, or null.
  const core::symbol::Entry *jump_table = nullptr;
};

template <typename Target>
concept ControlFlowTarget =
    std::is_base_of_v<MachineIR, typename Target::Line> && requires(const typename Target::Line &line) {
      { Target::Line::TYPE } -> std::convertible_to<int>;
      { Target::control_flow(line) } -> std::same_as<LineControlFlow>;
    };

// Returns null if the line is not a Target::Line.
template <ControlFlowTarget Target> const typename Target::Line *as_instruction(const MachineIR &line) {
  if (line.type() != Target::Line::TYPE) return nullptr;
  return static_cast<const typename Target::Line *>(&line);
}

// A run of lines that control enters only at the first and leaves only after the last.
struct MachineBlock {
  // Indices into the lines of the graph.
  core::Interval<u32> lines;
  // Control may arrive from, or leave to, a place outside the graph's edges. A return has no successors, known or not.
  bool has_unknown_predecessors = false, has_unknown_successors = false;
};

// The control flow between the blocks of a function or program. Changing the lines invalidates the graph.
// Assumes that control enters code only at a label or from the line above, and that a label ends a jump table.
class MachineCFG {
public:
  // The lines must be flattened and include every line that mentions a label declared in them.
  template <ControlFlowTarget Target> static MachineCFG from_lines(std::span<MachineIR *const> lines);
  // In line order. The other members identify a block by its index here.
  std::span<const MachineBlock> blocks() const;
  // Returns block indices in increasing order, without duplicates.
  std::span<const u32> successors(u32 block) const;
  std::span<const u32> predecessors(u32 block) const;
  // Returns the index of the block starting at the label, or nullopt if there is none (e.g., a label on data).
  std::optional<u32> find_block(const core::symbol::Entry *label) const;

private:
  // The control flows are indexed by line, with nullopt for a line that is not an instruction.
  MachineCFG(std::span<MachineIR *const> lines, std::span<const std::optional<LineControlFlow>> flows);

  std::vector<MachineBlock> _blocks;
  bts::RaggedArray<u32> _successors, _predecessors;
  std::unordered_map<const core::symbol::Entry *, u32> _blocks_by_label;
};

template <ControlFlowTarget Target> MachineCFG MachineCFG::from_lines(std::span<MachineIR *const> lines) {
  std::vector<std::optional<LineControlFlow>> flows(lines.size());
  for (std::size_t i = 0; i < lines.size(); ++i)
    if (const auto *line = as_instruction<Target>(*lines[i])) flows[i] = Target::control_flow(*line);
  return MachineCFG(lines, flows);
}

} // namespace pepp::tc
