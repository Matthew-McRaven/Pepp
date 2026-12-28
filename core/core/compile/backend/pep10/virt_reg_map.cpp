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

#include "core/compile/backend/pep10/virt_reg_map.hpp"
#include <algorithm>
#include <stdexcept>
#include <variant>
#include "core/compile/backend/pep10/symbols.hpp"
#include "core/compile/backend/pep10/unsupported.hpp"
#include "core/compile/ir_ssa/data_type.hpp"

namespace pepp::tc::backend::pep10 {

ValueLocation VirtRegMap::location_of(ssa::Ref ref) const {
  // undef may be any value, so choose 0, as the interpreter does.
  if (ref == ssa::undef) return immediate_location(0);
  else if (!ref.is_tmp()) {
    const std::optional<ssa::BaseOffset> constant = ssa::constant_base_offset(_info.fn, ref);
    if (!constant) unsupported("a constant other than an integer or an address");
    return location_of(*constant);
  }

  const ssa::TmpID tmp = ref.tmp_id();
  if (const ssa::BaseOffset *known = _info.base_offsets.find(tmp)) return location_of(*known);
  else if (const regalloc::RegisterID reg = _registers[tmp.value]) return {reg};
  else if (const auto memory = equivalent_memory_location(tmp)) return *memory;
  else if (_labels[tmp.value]) return slot_location(tmp);
  else unsupported("a temporary with neither a register nor a slot label");
}

ValueLocation VirtRegMap::location_of(const ssa::BaseOffset &value) const {
  if (const auto *symbol = std::get_if<bts::StringID>(&value.base)) return symbol_location(*symbol, value.offset);
  else if (const auto *slot = std::get_if<ssa::TmpID>(&value.base))
    return {.slot_address = slot_location(*slot, value.offset).operand};
  else return immediate_location(value.offset);
}

std::optional<ValueLocation> VirtRegMap::equivalent_memory_location(ssa::TmpID tmp) const {
  const auto &address = _info.equivalent_memory[tmp.value];
  if (!address || _registers[tmp.value]) return std::nullopt;
  return memory_location(location_of(*address));
}

const ssa::IndexedAddress *VirtRegMap::find_indexed_address(ssa::TmpID pointer) const {
  const auto &indexed = _info.indexed_addresses[pointer.value];
  if (!indexed) return nullptr;
  // For a symbol or integer, indexing saves an instruction only if X holds the pointer.
  else if (!ssa::base_tmp(indexed->known_address) && _registers[pointer.value] != register_x) return nullptr;
  return &*indexed;
}

std::optional<ValueLocation> VirtRegMap::indexed_location(ssa::Ref pointer) const {
  if (!pointer.is_tmp()) return std::nullopt;
  const ssa::IndexedAddress *indexed = find_indexed_address(pointer.tmp_id());
  if (!indexed) return std::nullopt;
  return indexed_memory_location(location_of(indexed->known_address));
}

ValueLocation VirtRegMap::word_location(ssa::Ref ref, u32 word) const {
  if (ref == ssa::undef) return immediate_location(0);

  std::optional<ssa::BaseOffset> constant;
  if (!ref.is_tmp()) constant = ssa::constant_base_offset(_info.fn, ref);
  else if (const ssa::BaseOffset *known = _info.base_offsets.find(ref.tmp_id())) constant = *known;
  else if (_registers[ref.index]) throw std::logic_error("VirtRegMap: a wide temporary has a register");
  else {
    const u32 offset = word_offset(ssa::size_of(_info.fn.tmps[ref.index].cls), word);
    if (const auto memory = equivalent_memory_location(ref.tmp_id())) return with_offset(*memory, offset);
    else return slot_location(ref.tmp_id(), offset);
  }

  if (!constant || constant->has_base()) unsupported("a wide constant other than an integer");
  return immediate_location(constant->offset >> (8 * word_bytes * word));
}

ValueLocation VirtRegMap::slot_location(ssa::TmpID tmp, i64 offset) const {
  const asmb::SymbolReference reference{.target = {.symbol = _labels[tmp.value], .addend = offset}, .size = word_bytes};
  return {{}, pep::AddrMode::S, reference};
}

ValueLocation VirtRegMap::symbol_location(bts::StringID name, i64 offset) const {
  return {{}, pep::AddrMode::I, symbol_reference(_context, _info.module.names.text(name), offset)};
}

ValueLocation VirtRegMap::hidden_pointer_location() const {
  return {{}, pep::AddrMode::S, word_immediate(_frame.size + return_address_bytes)};
}

bool VirtRegMap::is_register_used(regalloc::RegisterID reg, ssa::ProgramPoint point) const {
  // Ignore the result, since the instruction writes it last. Callers must push an operand sharing the result's register
  // before overwriting that register.
  const ssa::Ref result = point.ins() ? point.ins()->to : ssa::Ref{};
  const auto holds = [&](ssa::TmpID tmp) { return ssa::Ref::tmp(tmp) != result && _registers[tmp.value] == reg; };
  return std::ranges::any_of(_info.liveness.live_after(point), holds);
}

bool VirtRegMap::is_read(ssa::TmpID tmp) const { return !_info.use_defs.uses(tmp).empty(); }

bool VirtRegMap::shares_slot(ssa::Ref ref, ssa::TmpID tmp) const {
  if (!ref.is_tmp()) return false;
  const ssa::TmpID source = ref.tmp_id();
  return !_registers[source.value] && !_registers[tmp.value] && !_info.base_offsets.find(source) &&
         _frame.offsets[source.value] == _frame.offsets[tmp.value];
}

} // namespace pepp::tc::backend::pep10
