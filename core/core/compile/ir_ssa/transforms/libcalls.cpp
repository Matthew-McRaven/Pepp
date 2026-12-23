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
#include <optional>
#include <string>
#include <string_view>
#include "core/compile/ir_ssa/builder.hpp"

namespace pepp::tc::ssa {
namespace {
// The compiler-rt function of an operation. Its name is the prefix, a letter for the width, and "i3".
struct Libcall {
  Op op;
  std::string_view prefix;
  // A shift takes its count as an int, whatever the width of the value.
  bool is_shift = false;
};
constexpr std::array libcalls{
    Libcall{Op::Mul, "__mul"},        Libcall{Op::Div, "__div"},        Libcall{Op::Udiv, "__udiv"},
    Libcall{Op::Rem, "__mod"},        Libcall{Op::Urem, "__umod"},      Libcall{Op::Shl, "__ashl", true},
    Libcall{Op::Sar, "__ashr", true}, Libcall{Op::Shr, "__lshr", true},
};

const Libcall *find_libcall(Op op) {
  const auto it = std::ranges::find(libcalls, op, &Libcall::op);
  return it == libcalls.end() ? nullptr : &*it;
}

// Returns the compiler-rt letter for the width of an integer class (h, s or d).
char width_letter(ValueClass cls) {
  switch (cls) {
  case ValueClass::I16: return 'h';
  case ValueClass::I32: return 's';
  default: return 'd';
  }
}

// Returns the name of the compiler-rt function for the operation in an integer class (e.g., __mulhi3).
std::string libcall_name(const Libcall &libcall, ValueClass cls) {
  return std::string(libcall.prefix) + width_letter(cls) + "i3";
}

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

std::optional<LibcallOperation> find_libcall_operation(std::string_view symbol) {
  for (const Libcall &libcall : libcalls)
    for (const ValueClass cls : {ValueClass::I16, ValueClass::I32, ValueClass::I64})
      if (libcall_name(libcall, cls) == symbol) return LibcallOperation{libcall.op, cls, libcall.is_shift};
  return std::nullopt;
}

} // namespace pepp::tc::ssa
