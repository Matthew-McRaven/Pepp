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

#include "core/compile/backend/pep10/calling_convention.hpp"
#include "core/compile/ir_tac/data_type.hpp"
#include "core/formats/dwarf/call_frame.hpp"
#include "core/math/bitmanip/enums.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::pep10 {

const pepp::bts::CommonInformationEntry &common_information_entry() {
  using enum pepp::bts::CallFrameOpcodes;
  constexpr u8 sp = pep::dwarf_register_number(pep::Register::SP), pc = pep::dwarf_register_number(pep::Register::PC);
  // On entry, SP points to the return address, just below the CFA (DWARF 5 Sections 6.4.2.2 and 6.4.2.3).
  static constexpr u8 initial_instructions[] = {bits::to_underlying(DW_CFA_def_cfa), sp, return_address_bytes,
                                                bits::to_underlying(DW_CFA_offset) | pc, 1};
  static constexpr pepp::bts::CommonInformationEntry ret{.address_size = word_bytes,
                                                         .data_alignment_factor = -word_bytes,
                                                         .return_address_register = pc,
                                                         .initial_instructions = initial_instructions};
  return ret;
}

bool returns_in_memory(const tac::Signature &signature, const DataLayout &layout) {
  // A function with no result has no class.
  const auto cls = tac::promoted_class(signature.result.type, layout);
  return signature.result.aggregate || (cls && tac::size_of(*cls) > register_count * word_bytes);
}

ArgumentLocations locate_arguments(const tac::Signature &signature, const tac::Module &module) {
  const DataLayout &layout = module.subtarget.layout;
  ArgumentLocations ret;
  if (returns_in_memory(signature, layout)) ret.stack_bytes = layout.ptr_t.size;

  for (std::size_t i = 0; i < signature.params.size(); ++i) {
    const tac::AbiParam &param = signature.params[i];
    const bool by_value = param.is_byval();
    const u32 size =
        by_value ? module.types.at(param.aggregate.value).layout.size : tac::promoted_size(param.type, layout);
    if (i == 0 && !signature.variadic && !by_value && size <= word_bytes) ret.arguments.push_back({register_a});
    else {
      ret.arguments.push_back({{}, ret.stack_bytes});
      // Give every argument whole words, since a char argument is an i16 temporary moved by word instructions.
      ret.stack_bytes += bits::align_up(size, word_bytes);
    }
  }
  return ret;
}

} // namespace pepp::tc::backend::pep10
