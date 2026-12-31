/*
 * Copyright (c) 2025-2026 J. Stanley Warford, Matthew McRaven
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
#include <optional>
#include <type_traits>
#include "core/arch/pepx/isa/pep_instructions.hpp"
#include "core/compile/ir_machine/attr_argument.hpp"
#include "core/compile/ir_machine/line_base.hpp"
#include "core/compile/ir_machine/line_directive.hpp"
#include "core/compile/ir_machine/operand.hpp"
#include "core/integers.h"

namespace pepp::tc::asmb_pep {
enum class IRType : int { Instruction = static_cast<int>(MachineIR::Type::FirstUser), AnnotateDirective };

struct InstructionLine;

// One Pep instruction. The ISA row it points at must outlive the instruction.
struct Instruction {
  using Line = InstructionLine;
  const pep::InstructionDefinition *row = nullptr;
  pep::AddrMode mode = pep::AddrMode::INVALID;
  // True if the line belongs to a volatile access, which optimizations must not change. False for parsed source.
  bool is_volatile = false;
  // The operand. Stays std::monostate for a unary row.
  asmb::Operand operand;
};

struct InstructionLine : public MachineIR {
  static constexpr int TYPE = static_cast<int>(IRType::Instruction);
  explicit InstructionLine(Instruction instruction) : instruction(instruction) {}
  std::optional<u64> object_code_size(u64 base_address) const override;
  int type() const override;
  Instruction instruction;
};

struct AnnotateDirective : public MachineIR {
  static constexpr int TYPE = static_cast<int>(IRType::AnnotateDirective);
  enum class Which { END, EXPORT, INPUT, OUTPUT, SCALL } which;
  // Arg is an identifier, except for END, which has none
  AnnotateDirective(Which dir, Argument arg);
  const AAttribute *attribute(int type) const override;
  int type() const override;
  Argument argument;
};

bool defines_symbol(const MachineIR &line);

static_assert(std::is_trivially_destructible_v<InstructionLine>);
static_assert(std::is_trivially_destructible_v<AnnotateDirective>);
} // namespace pepp::tc::asmb_pep
