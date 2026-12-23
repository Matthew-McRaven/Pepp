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
#include <bit>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "core/compile/ir_ssa/builder.hpp"
#include "core/compile/ir_ssa/pass_context.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::ssa {
namespace {
// Indexed by LibcallCounter minus first_pass_counter.
constexpr std::array<std::string_view, 1> counter_names{"strength_reductions"};
static_assert(counter_names.size() == std::to_underlying(LibcallCounter::Count) - first_pass_counter,
              "expand_libcalls: name every LibcallCounter");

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

// Returns the base-2 logarithm of a constant truncated to the class's width, or nullopt if the truncated value is no
// power of two.
std::optional<i64> power_of_two(const Function &fn, Ref ref, ValueClass cls) {
  const auto value = integer_constant(fn, ref);
  if (!value) return std::nullopt;
  // Mask first, since -32768 in i16 is also 32768.
  const u64 masked = static_cast<u64>(*value) & mask_of(cls);
  if (!std::has_single_bit(masked)) return std::nullopt;
  return std::countr_zero(masked);
}

// Rewrites a multiplication, unsigned division or unsigned remainder by a power of two as a left shift, right shift or
// mask. Returns false for any other instruction or operand.
bool strength_reduce(Builder &builder, const Function &fn, Ins &ins) {
  const auto rewrite = [&](Op op, Ref value, i64 operand) {
    ins.op = Operation{op};
    ins.args = {value, builder.get_con(Con{operand})};
    return true;
  };
  if (ins.op.op == Op::Mul) {
    for (std::size_t i = 0; i < 2; ++i)
      if (const auto exponent = power_of_two(fn, ins.args[i], ins.cls))
        return rewrite(Op::Shl, ins.args[1 - i], *exponent);
    return false;
  }
  const auto exponent = power_of_two(fn, ins.args[1], ins.cls);
  if (!exponent) return false;
  if (ins.op.op == Op::Udiv) return rewrite(Op::Shr, ins.args[0], *exponent);
  else if (ins.op.op == Op::Urem)
    return rewrite(Op::And, ins.args[0], static_cast<i64>(bits::mask_bits(static_cast<u8>(*exponent))));
  return false;
}

// Declares the function unless the module already has it.
void declare(Module &module, bts::StringID name, const Signature &signature) {
  const auto has_name = [&](const auto &entry) { return entry.name == name; };
  if (std::ranges::any_of(module.declarations, has_name)) return;
  if (std::ranges::any_of(module.functions, [&](const auto &fn) { return has_name(*fn); })) return;
  module.declarations.push_back({name, {module.arena.copy_array<AbiParam>(signature.params), signature.result}});
}

// Expands the function's operations into calls, and returns the number rewritten as shifts or masks instead.
u64 expand(Module &module, Function &fn) {
  Builder builder(fn);
  u64 strength_reductions = 0;
  for (Block *block : fn.blocks)
    for (Ins &ins : block->ins) {
      const Libcall *libcall = find_libcall(ins.op.op);
      if (!libcall || !is_integer(ins.cls) || is_constant_shift(fn, ins)) continue;
      // Shifts and masks are inline, so a power of two avoids a call.
      if (strength_reduce(builder, fn, ins)) {
        ++strength_reductions;
        continue;
      }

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
  return strength_reductions;
}
} // namespace

std::string_view libcall_counter_name(u32 index) noexcept { return pass_counter_name(counter_names, index); }

void expand_libcalls(Module &module, PassContext *context) {
  for (const auto &fn : module.functions) {
    const u64 strength_reductions = expand(module, *fn);
    if (context) context->count(*fn, std::to_underlying(LibcallCounter::StrengthReductions), strength_reductions);
  }
}

std::optional<LibcallOperation> find_libcall_operation(std::string_view symbol) {
  for (const Libcall &libcall : libcalls)
    for (const ValueClass cls : {ValueClass::I16, ValueClass::I32, ValueClass::I64})
      if (libcall_name(libcall, cls) == symbol) return LibcallOperation{libcall.op, cls, libcall.is_shift};
  return std::nullopt;
}

} // namespace pepp::tc::ssa
