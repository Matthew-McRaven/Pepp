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
#include "core/compile/ir_ssa/transforms/libcalls.hpp"
#include <algorithm>
#include <array>
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/module.hpp"
#include "core/compile/ir_ssa/runtime_libcalls.hpp"

namespace pepp::tc::ssa {
namespace {
// Returns true for a shift by a constant, which the backend expands inline.
bool is_constant_shift(const Function &fn, const Ins &ins) {
  const Op op = ins.op.op;
  return (op == Op::Shl || op == Op::Sar || op == Op::Shr) && integer_constant(fn, ins.args[1]).has_value();
}

// Declares the function unless the module already has it.
void declare(Module &module, bts::StringID name, const Signature &signature) {
  const auto has_name = [&](const auto &entry) { return entry.name == name; };
  if (std::ranges::any_of(module.declarations, has_name)) return;
  if (std::ranges::any_of(module.functions, [&](const auto &fn) { return has_name(*fn); })) return;
  module.declarations.push_back({name, {module.arena.copy_array<AbiParam>(signature.params), signature.result}});
}

void expand(Module &module, Function &fn) {
  Builder builder(fn);
  for (Block *block : fn.blocks)
    for (Ins &ins : block->ins) {
      const Libcall *libcall = find_libcall(ins.op.op);
      if (!libcall || !is_integer(ins.cls) || is_constant_shift(fn, ins)) continue;
      const bts::StringID symbol = module.names.intern(libcall_name(*libcall, ins.cls));
      const AbiParam param{.type = data_type_of(ins.cls)};
      const AbiParam count{.type = data_type_of(ValueClass::I16)};
      std::array<AbiParam, 2> params{param, libcall->is_shift ? count : param};
      const Signature signature{.params = params, .result = param};
      declare(module, symbol, signature);

      std::array<Ref, 2> arguments = ins.args;
      const Ref site = builder.new_call_site({arguments, signature});
      ins.op = Operation{Op::Call};
      ins.args = {builder.get_con(Con{SymbolAddress{symbol, 0}}), site};
    }
}
} // namespace

void expand_libcalls(Module &module) {
  for (const auto &fn : module.functions) expand(module, *fn);
}

} // namespace pepp::tc::ssa
