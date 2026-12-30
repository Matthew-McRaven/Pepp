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
#include "core/compile/backend/riscv/calling_convention.hpp"
#include <algorithm>
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/backend/unsupported.hpp"
#include "core/math/bitmanip/log2.hpp"

namespace pepp::tc::backend::riscv {

namespace {
// TODO: pass floating-point values.
void check_type(const tac::AbiParam &param) {
  if (param.type.encoding == tac::Encoding::Float) unsupported("an argument or result of floating-point type");
}

// Assigns registers and stack bytes to successive arguments.
class ArgumentAllocator {
public:
  explicit ArgumentAllocator(ArgumentLocations &used) : _used(used) {}

  ArgumentLocation allocate(ObjectLayout layout, bool is_unnamed, const DataLayout &target) {
    ArgumentLocation ret{.is_indirect = target.passes_by_reference(layout)};
    if (ret.is_indirect) layout = {word_bytes, word_bytes};
    constexpr u32 count = argument_registers.size();
    // An unnamed argument with the alignment of two words starts at an even register.
    if (is_unnamed && layout.align > word_bytes) _used.register_count = bits::align_up(_used.register_count, 2);
    if (_used.register_count == count)
      _used.stack_bytes = bits::align_up(_used.stack_bytes, std::max<u32>(layout.align, word_bytes));
    for (u64 offset = 0; offset < layout.size; offset += word_bytes)
      if (_used.register_count < count) ret.words.push_back({register_ref(argument_registers[_used.register_count++])});
      else {
        ret.words.push_back({.stack_offset = _used.stack_bytes});
        _used.stack_bytes += word_bytes;
      }
    return ret;
  }

private:
  ArgumentLocations &_used;
};
} // namespace

ArgumentLocations locate_arguments(const tac::Signature &signature, const tac::Module &module) {
  const DataLayout &target = module.subtarget.layout;
  ArgumentLocations ret;
  if (signature.result.type.bits) {
    check_type(signature.result);
    // The psABI returns a value in the registers of a first named argument.
    ArgumentLocations result_use;
    ret.result = ArgumentAllocator(result_use).allocate(tac::argument_layout(signature.result, module), false, target);
    if (ret.result.is_indirect) ret.register_count = 1;
  }
  ArgumentAllocator allocator(ret);
  const std::size_t named = signature.params.size() - signature.unnamed_params;
  for (std::size_t i = 0; i < signature.params.size(); ++i) {
    check_type(signature.params[i]);
    ret.arguments.push_back(allocator.allocate(tac::argument_layout(signature.params[i], module), i >= named, target));
  }
  return ret;
}

} // namespace pepp::tc::backend::riscv
