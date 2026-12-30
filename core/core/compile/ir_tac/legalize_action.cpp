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
#include "core/compile/ir_tac/legalize_action.hpp"
#include <algorithm>
#include <array>
#include <span>
#include "core/compile/ir_tac/data_type.hpp"
#include "core/compile/ir_tac/function.hpp"
#include "core/compile/ir_tac/opcode.hpp"
#include "core/compile/ir_tac/value_class.hpp"
#include "core/compile/target/subtarget.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::tac {
namespace {
using enum LegalizeAction;
using enum Opcode;
using riscv::Extensions;
using namespace bits;

struct ActionRow {
  std::span<const Opcode> opcodes;
  ClassSet classes;
  Extensions required_extensions = Extensions::None;
  bool constant_shift_only = false;
  LegalizeAction action;
};

constexpr std::array multiplications{Mul};
constexpr std::array divisions{Div, Udiv, Rem, Urem};
constexpr std::array shifts{Shl, Sar, Shr};
constexpr std::array add_sub_logic_cmp{Add, Sub, Neg, And, Or, Xor, Cmp};

// The first matching row wins, so list specific rows before general ones.
constexpr auto pep_actions = std::to_array<ActionRow>({
    {.opcodes = multiplications, .classes = integer_classes, .action = LibCall},
    {.opcodes = divisions, .classes = integer_classes, .action = LibCall},
    {.opcodes = shifts, .classes = integer_classes, .constant_shift_only = true, .action = Legal},
    {.opcodes = shifts, .classes = integer_classes, .action = LibCall},
});
constexpr auto rv32_actions = std::to_array<ActionRow>({
    {.opcodes = multiplications, .classes = {.i32 = true}, .required_extensions = Extensions::Zmmul, .action = Legal},
    {.opcodes = multiplications, .classes = {.i64 = true}, .required_extensions = Extensions::Zmmul, .action = Expand},
    {.opcodes = multiplications, .classes = {.i32 = true, .i64 = true}, .action = LibCall},
    {.opcodes = divisions, .classes = {.i32 = true}, .required_extensions = Extensions::M, .action = Legal},
    {.opcodes = divisions, .classes = {.i32 = true, .i64 = true}, .action = LibCall},
    {.opcodes = shifts, .classes = {.i64 = true}, .constant_shift_only = true, .action = Expand},
    {.opcodes = shifts, .classes = {.i64 = true}, .action = LibCall},
    {.opcodes = add_sub_logic_cmp, .classes = {.i64 = true}, .action = Expand},
});

std::span<const ActionRow> find_actions(Architecture arch) {
  switch (arch) {
  case Architecture::PEP8: [[fallthrough]];
  case Architecture::PEP9: [[fallthrough]];
  case Architecture::PEP10: return pep_actions;
  case Architecture::RISCV: return rv32_actions;
  default: return {};
  }
}

// Returns a cmp's operand class, or any other instruction's result class.
ValueClass legalized_class(const Ins &ins) {
  return ins.op.opcode == Cmp ? value_class(ins.op.type()).value() : ins.cls;
}

bool matches(const ActionRow &row, Extensions extensions, const Function &fn, const Ins &ins) {
  return std::ranges::contains(row.opcodes, ins.op.opcode) && row.classes[legalized_class(ins)] &&
         (extensions & row.required_extensions) == row.required_extensions &&
         (!row.constant_shift_only || integer_constant(fn, ins.args[1]));
}
} // namespace

LegalizeAction operation_action(const Subtarget &subtarget, const Function &fn, const Ins &ins) {
  for (const auto &row : find_actions(subtarget.layout.arch))
    if (matches(row, subtarget.extensions, fn, ins)) return row.action;
  return Legal;
}

} // namespace pepp::tc::tac
