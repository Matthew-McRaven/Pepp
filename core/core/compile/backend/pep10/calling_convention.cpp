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
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::pep10 {

bool returns_in_memory(const tac::Signature &signature, const DataLayout &layout) {
  // A function with no result has no class.
  const auto cls = tac::promoted_class(signature.result.type, layout);
  return signature.result.aggregate || (cls && tac::size_of(*cls) > register_count * word_bytes);
}

ArgumentLocations locate_arguments(const tac::Signature &signature, const tac::Module &module) {
  const DataLayout &layout = module.layout;
  ArgumentLocations ret;
  if (returns_in_memory(signature, layout)) ret.stack_bytes = layout.ptr_t.size;

  for (std::size_t i = 0; i < signature.params.size(); ++i) {
    const tac::AbiParam &param = signature.params[i];
    const bool by_value = param.is_byval();
    const u32 size = by_value ? module.types.at(param.aggregate.value).layout.size
                              : tac::size_of(tac::promoted_class(param.type, layout).value());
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
