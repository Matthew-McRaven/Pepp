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
#include "core/compile/backend/pep10/redundant_loads.hpp"
#include <algorithm>
#include <compare>
#include <iterator>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>
#include "core/arch/pepx/isa/pep_opcodes.hpp"
#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/backend/pep10/target.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/ds/sorted_vector.hpp"
#include "core/langs/asmb/expression_operand.hpp"

namespace pepp::tc::backend::pep10 {
namespace {

// A value held by a register, described by a load that produces it.
struct RegisterValue {
  pep::Register reg;
  // I or S.
  pep::AddrMode mode;
  // The value itself in mode I, or a word's offset from SP in mode S.
  u16 specifier;
  auto operator<=>(const RegisterValue &) const = default;
};

// Returns the low 16 bits of an immediate or a constant symbol plus its addend. Returns nullopt for other operands.
std::optional<u16> constant_word(const asmb::Operand &operand) {
  if (const auto *immediate = std::get_if<asmb::Immediate>(&operand)) return static_cast<u16>(immediate->value);
  const auto *reference = std::get_if<asmb::SymbolReference>(&operand);
  if (!reference || !reference->target.symbol->is_constant()) return std::nullopt;
  const u64 value = reference->target.symbol->value->value()();
  return static_cast<u16>(value + reference->target.addend);
}

// Returns the value loaded by LDWr, or nullopt for a volatile load, an untracked operand or any other instruction.
std::optional<RegisterValue> loaded_value(const asmb_pep::Instruction &instruction) {
  using enum pep::AddrMode;
  if (instruction.row->behavior != pep::SharedOpBehavior::LDW || instruction.is_volatile) return std::nullopt;
  // Programs rarely reload a symbol's address, so mode I tracks only literals.
  const bool is_literal = instruction.mode == I && std::holds_alternative<asmb::Immediate>(instruction.operand);
  const auto specifier = is_literal || instruction.mode == S ? constant_word(instruction.operand) : std::nullopt;
  if (!specifier) return std::nullopt;
  else return RegisterValue{.reg = instruction.row->target, .mode = instruction.mode, .specifier = *specifier};
}

void forget_slots(std::vector<RegisterValue> &values) {
  std::erase_if(values, [](const RegisterValue &held) { return held.mode == pep::AddrMode::S; });
}

// Adjusts the slots' offsets for an SP moved by ADDSP or SUBSP. Forgets the slots if the distance is unknown.
void transfer_stack_adjustment(const asmb_pep::Instruction &instruction, std::vector<RegisterValue> &values) {
  const auto bytes = instruction.mode == pep::AddrMode::I ? constant_word(instruction.operand) : std::nullopt;
  if (!bytes) return forget_slots(values);
  const bool is_add = instruction.row->behavior == pep::SharedOpBehavior::ADDSP;
  const u16 shift = static_cast<u16>(is_add ? -*bytes : *bytes);
  for (RegisterValue &held : values)
    if (held.mode == pep::AddrMode::S) held.specifier = static_cast<u16>(held.specifier + shift);
  // Wrapping an offset breaks the order.
  std::ranges::sort(values);
}

// Forgets the slots possibly overwritten by the store. A nonvolatile STWr leaves its register holding the slot.
void transfer_store(const asmb_pep::Instruction &instruction, std::vector<RegisterValue> &values) {
  const bool is_word = instruction.row->behavior == pep::SharedOpBehavior::STW;
  const auto offset = instruction.mode == pep::AddrMode::S ? constant_word(instruction.operand) : std::nullopt;
  if (offset) {
    // Compare modulo 2^16, since an offset may wrap.
    const u16 size = is_word ? word_bytes : 1;
    std::erase_if(values, [&](const RegisterValue &held) {
      const u16 after = static_cast<u16>(held.specifier - *offset);
      const u16 before = static_cast<u16>(*offset - held.specifier);
      return held.mode == pep::AddrMode::S && (after < size || before < word_bytes);
    });
    if (is_word && !instruction.is_volatile)
      bts::insert_sorted(values, {.reg = instruction.row->target, .mode = pep::AddrMode::S, .specifier = *offset});
  } else {
    // A label's address is in static data, outside every slot.
    const bool is_static = instruction.mode == pep::AddrMode::D && asmb::is_symbol(instruction.operand) &&
                           !constant_word(instruction.operand);
    if (!is_static) forget_slots(values);
  }
}

// Updates the values held by A and X for the effect of one line.
void transfer(const asmb_pep::InstructionLine &line, std::vector<RegisterValue> &values) {
  using enum pep::SharedOpBehavior;
  const asmb_pep::Instruction &instruction = line.instruction;
  const pep::SharedOpBehavior behavior = instruction.row->behavior;
  // Pep10Target::registers_written() reports none for a trap, so test for one first.
  if (pep::is_call(behavior)) return values.clear();
  else if (behavior == ADDSP || behavior == SUBSP) return transfer_stack_adjustment(instruction, values);
  else if (behavior == MOVASP) return forget_slots(values);
  else if (pep::is_store(behavior)) return transfer_store(instruction, values);
  const auto loaded = loaded_value(instruction);
  if (loaded && std::ranges::binary_search(values, *loaded)) return;
  const u8 written = Pep10Target::registers_written(line);
  std::erase_if(values, [&](const RegisterValue &held) { return (written & pep::mask_of(held.reg)) != 0; });
  if (loaded) bts::insert_sorted(values, *loaded);
}

// Returns the values held by A and X at the start of a block, or nullopt if no predecessor is computed yet.
std::optional<std::vector<RegisterValue>>
held_in(const MachineCFG &graph, const std::vector<std::optional<std::vector<RegisterValue>>> &held_out, u32 block) {
  if (graph.blocks()[block].has_unknown_predecessors) return std::vector<RegisterValue>{};
  std::optional<std::vector<RegisterValue>> ret;
  for (const u32 predecessor : graph.predecessors(block)) {
    const auto &values = held_out[predecessor];
    if (!values) continue;
    else if (!ret) ret = values;
    else {
      std::vector<RegisterValue> common;
      std::ranges::set_intersection(*ret, *values, std::back_inserter(common));
      ret = std::move(common);
    }
  }
  return ret;
}
} // namespace

void remove_redundant_loads(MachineFunction &function, asmb::Context &ctx) {
  const MachineLiveness<Pep10Target> liveness(function.lines);
  const MachineCFG &graph = liveness.graph();
  const auto blocks = graph.blocks();
  // Indexed by block, with nullopt until a block is computed.
  std::vector<std::optional<std::vector<RegisterValue>>> held_out(blocks.size());
  // Indexed by line.
  std::vector<bool> redundant(function.lines.size());
  bool changed;
  // The loop terminates, since recomputing a block can only remove values.
  do {
    changed = false;
    for (u32 block = 0; block < blocks.size(); ++block) {
      auto values = held_in(graph, held_out, block);
      if (!values) continue;
      const auto lines = blocks[block].lines;
      for (u32 i = lines.lower(); i <= lines.upper(); ++i) {
        const auto *line = as_instruction<Pep10Target>(*function.lines[i]);
        if (!line) continue;
        const auto loaded = loaded_value(line->instruction);
        // A later line may read the N and Z set by the load.
        redundant[i] =
            loaded && std::ranges::binary_search(*values, *loaded) && (liveness.live_after(i) & pep::nz_bits) == 0;
        transfer(*line, *values);
      }
      changed |= values != held_out[block];
      held_out[block] = std::move(values);
    }
  } while (changed);
  std::vector<MachineIR *> kept;
  for (std::size_t i = 0; i < function.lines.size(); ++i)
    if (!redundant[i]) kept.push_back(function.lines[i]);
  function.lines = ctx.arena().copy_array(std::span<MachineIR *const>(kept));
}

} // namespace pepp::tc::backend::pep10
