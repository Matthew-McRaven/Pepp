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
#include "core/compile/backend/riscv/asm_printer.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <string_view>
#include <vector>
#include "core/compile/backend/codegen_module.hpp"
#include "core/compile/backend/riscv/calling_convention.hpp"
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/backend/symbols.hpp"
#include "core/compile/backend/unsupported.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/macro.hpp"
#include "core/compile/macro/macro_table.hpp"
#include "core/langs/asmb_riscv/expression_options.hpp"

namespace pepp::tc::backend::riscv {

namespace {
using namespace tac;
using ::riscv::hi20, ::riscv::lo12;

constexpr u8 ra = static_cast<u8>(ABIReg::ra);

struct ArithmeticRow {
  Opcode opcode;
  RvOp op;
  // Takes an immediate second operand. INVALID if RV32I has no such instruction.
  RvOp immediate_op;
  // None unless the opcode is Cmp.
  Predicate predicate = Predicate::None;
};
constexpr auto arithmetic_rows = std::to_array<ArithmeticRow>({
    {Opcode::Add, RvOp::ADD, RvOp::ADDI},
    {Opcode::Sub, RvOp::SUB, RvOp::INVALID},
    {Opcode::And, RvOp::AND, RvOp::ANDI},
    {Opcode::Or, RvOp::OR, RvOp::ORI},
    {Opcode::Xor, RvOp::XOR, RvOp::XORI},
    {Opcode::Shl, RvOp::SLL, RvOp::SLLI},
    {Opcode::Shr, RvOp::SRL, RvOp::SRLI},
    {Opcode::Sar, RvOp::SRA, RvOp::SRAI},
    {Opcode::Cmp, RvOp::SLT, RvOp::SLTI, Predicate::Slt},
    {Opcode::Cmp, RvOp::SLTU, RvOp::SLTIU, Predicate::Ult},
});

struct MemoryRow {
  Opcode opcode;
  // Has 0 bits for a load without a data type.
  DataType type;
  RvOp op;
};
constexpr auto memory_rows = std::to_array<MemoryRow>({
    {Opcode::Load, {}, RvOp::LW},
    {Opcode::Load, {Encoding::Signed, 8}, RvOp::LB},
    {Opcode::Load, {Encoding::Unsigned, 8}, RvOp::LBU},
    {Opcode::Load, {Encoding::Signed, 16}, RvOp::LH},
    {Opcode::Load, {Encoding::Unsigned, 16}, RvOp::LHU},
    {Opcode::Store, {Encoding::Bits, 8}, RvOp::SB},
    {Opcode::Store, {Encoding::Bits, 16}, RvOp::SH},
    {Opcode::Store, {Encoding::Bits, 32}, RvOp::SW},
});

struct BranchRow {
  Predicate predicate;
  RvOp op;
};
constexpr auto branch_rows = std::to_array<BranchRow>({
    {Predicate::Eq, RvOp::BEQ},
    {Predicate::Ne, RvOp::BNE},
    {Predicate::Slt, RvOp::BLT},
    {Predicate::Sge, RvOp::BGE},
    {Predicate::Ult, RvOp::BLTU},
    {Predicate::Uge, RvOp::BGEU},
});

template <typename Rows, typename Matches> const auto &find_row(const Rows &rows, const Matches &matches) {
  const auto row = std::ranges::find_if(rows, matches);
  if (row == rows.end()) throw std::logic_error("AsmPrinter: no RV32I instruction executes the operation");
  return *row;
}

u8 number(Ref reg) {
  if (reg.kind != RefKind::Reg) throw std::logic_error("AsmPrinter: the operand is not a register");
  return static_cast<u8>(reg.index);
}

asmb::Operand immediate(i64 value) {
  return asmb::Immediate{.value = static_cast<u64>(value), .size = 4, .format = asmb::LiteralFormat::SignedDecimal};
}

class AsmPrinter {
public:
  AsmPrinter(const Function &fn, const Module &module, asmb::Streamer<asmb_riscv::Instruction> &streamer)
      : _fn(fn), _module(module), _streamer(streamer), _labels(fn.blocks.size()) {
    for (std::size_t i = 1; i < _labels.size(); ++i) _labels[i] = streamer.context().local_symbol();
  }

  std::vector<JumpTable> append_function() {
    // The prologue has no location, so it takes this source line and no lexical block.
    set_current_location(_streamer, _fn, Function::prologue_location);
    for (std::size_t i = 0; i < _fn.blocks.size(); ++i) {
      if (_labels[i]) _streamer.append_label(_labels[i]);
      for (const Ins &ins : _fn.blocks[i]->ins) {
        set_current_location(_streamer, _fn, ins.location());
        append(ins);
      }
      set_current_location(_streamer, _fn, _fn.blocks[i]->terminator.location);
      append(_fn.blocks[i]->terminator, i + 1 < _fn.blocks.size() ? _fn.blocks[i + 1] : nullptr);
    }
    // Lines appended after the function, such as data, have no source line.
    _streamer.set_current_location({});
    return std::move(_jump_tables);
  }

private:
  // A base register plus a 12-bit offset.
  struct Address {
    u8 base;
    asmb::Operand offset;
  };

  asmb::Operand modified_symbol(std::string_view modifier, const SymbolAddress &address) {
    asmb::Context &ctx = _streamer.context();
    const auto symbol = symbol_reference(ctx, _module.subtarget.layout, _module.names.text(address.symbol), 0);
    return asmb_riscv::modified_symbol(ctx, modifier, *symbol.target.symbol, address.offset);
  }

  // Returns the operand's base and offset, after appending any instructions that compute the upper bits.
  Address append_address(Ref ref, u8 upper) {
    if (const SymbolAddress *address = symbol_address(_fn, ref)) {
      _streamer.append_instruction({.op = RvOp::LUI, .rd = upper, .imm = modified_symbol("%hi", *address)});
      return {upper, modified_symbol("%lo", *address)};
    } else if (ref.kind == RefKind::Reg) return {number(ref), immediate(0)};
    else if (ref.kind != RefKind::Mem) throw std::logic_error("AsmPrinter: the operand is not an address");
    const auto [base, offset] = _fn.mems[ref.index];
    if (is_immediate(offset)) return {number(base), immediate(offset)};
    // The lui would overwrite the base.
    if (upper == number(base)) upper = number(scratch);
    _streamer.append_instruction({.op = RvOp::LUI, .rd = upper, .imm = immediate(hi20(offset))});
    _streamer.append_instruction({.op = RvOp::ADD, .rd = upper, .rs1 = upper, .rs2 = number(base)});
    return {upper, immediate(lo12(offset))};
  }

  void append(const Ins &ins) {
    switch (ins.op.opcode) {
    case Opcode::Nop: return;
    case Opcode::Copy: return append_copy(number(ins.to), ins.args[0]);
    case Opcode::Call: return append_call(ins.args[0]);
    case Opcode::Load: {
      const auto [base, offset] = append_address(ins.args[0], number(ins.to == zero ? scratch : ins.to));
      _streamer.append_instruction({.op = memory_op(ins), .rd = number(ins.to), .rs1 = base, .imm = offset});
      return;
    }
    case Opcode::Store: {
      const auto [base, offset] = append_address(ins.args[1], number(scratch));
      _streamer.append_instruction({.op = memory_op(ins), .rs1 = base, .rs2 = number(ins.args[0]), .imm = offset});
      return;
    }
    default: return append_arithmetic(ins);
    }
  }

  static RvOp memory_op(const Ins &ins) {
    return find_row(memory_rows,
                    [&](const MemoryRow &row) { return row.opcode == ins.op.opcode && row.type == ins.op.type(); })
        .op;
  }

  void append_arithmetic(const Ins &ins) {
    const auto predicate = ins.op.opcode == Opcode::Cmp ? ins.op.predicate() : Predicate::None;
    const auto matches = [&](const ArithmeticRow &row) {
      return row.opcode == ins.op.opcode && row.predicate == predicate;
    };
    const u8 rd = number(ins.to), rs1 = number(ins.args[0]);
    if (const auto constant = integer_constant(_fn, ins.args[1])) {
      const RvOp op = find_row(arithmetic_rows, matches).immediate_op;
      if (op == RvOp::INVALID || !is_immediate(*constant))
        throw std::logic_error("AsmPrinter: no RV32I instruction takes the immediate");
      _streamer.append_instruction({.op = op, .rd = rd, .rs1 = rs1, .imm = immediate(*constant)});
    } else
      _streamer.append_instruction(
          {.op = find_row(arithmetic_rows, matches).op, .rd = rd, .rs1 = rs1, .rs2 = number(ins.args[1])});
  }

  void append_copy(u8 rd, Ref source) {
    if (source == undef) return;
    else if (const auto constant = integer_constant(_fn, source)) return append_constant(rd, *constant);
    const auto [base, offset] = append_address(source, rd);
    _streamer.append_instruction({.op = RvOp::ADDI, .rd = rd, .rs1 = base, .imm = offset});
  }

  void append_constant(u8 rd, i64 value) {
    const i64 high = hi20(value), low = lo12(value);
    if (high != 0) _streamer.append_instruction({.op = RvOp::LUI, .rd = rd, .imm = immediate(high)});
    if (low != 0 || high == 0)
      _streamer.append_instruction(
          {.op = RvOp::ADDI, .rd = rd, .rs1 = high != 0 ? rd : number(zero), .imm = immediate(low)});
  }

  void append_call(Ref callee) {
    if (const SymbolAddress *address = symbol_address(_fn, callee)) append_direct_call(*address);
    else _streamer.append_instruction({.op = RvOp::JALR, .rd = ra, .rs1 = number(callee), .imm = immediate(0)});
  }
  // Expands the call pseudo-instruction, since GNU as accepts `call f` but not %call_plt.
  void append_direct_call(const SymbolAddress &address) {
    asmb::Context &ctx = _streamer.context();
    const std::array<MachineIR *, 2> lines{
        ctx.make_line<asmb_riscv::IntegerInstruction>(
            asmb_riscv::Instruction{.op = RvOp::AUIPC, .rd = ra, .imm = modified_symbol("%call_plt", address)}),
        ctx.make_line<asmb_riscv::IntegerInstruction>(
            asmb_riscv::Instruction{.op = RvOp::JALR, .rd = ra, .rs1 = ra, .imm = immediate(0)})};
    const std::array target{asmb::to_string(
        symbol_reference(ctx, _module.subtarget.layout, _module.names.text(address.symbol), address.offset))};
    const auto definition = ctx.macros().find("call", target.size());
    if (!definition) throw std::logic_error("AsmPrinter: the call pseudo-instruction is undefined");
    auto *call = _streamer.allocate_line<MacroInstantiation>(definition.get(), ctx.arena().copy_texts(target));
    call->lines = ctx.arena().copy_array<MachineIR *>(lines);
  }

  // Omits a jump to the next block.
  void append(const Terminator &terminator, const Block *next) {
    switch (terminator.op) {
    case TerminatorOp::Ret: _streamer.append_instruction({.op = RvOp::JALR, .rs1 = ra, .imm = immediate(0)}); return;
    case TerminatorOp::Trap: _streamer.append_instruction({.op = RvOp::EBREAK}); return;
    case TerminatorOp::Jump: return append_jump(*terminator.successors[0].block, next);
    case TerminatorOp::Brif: {
      const Block &taken = *terminator.successors[0].block, &other = *terminator.successors[1].block;
      const Predicate predicate = terminator.comparison.predicate();
      const bool is_inverted = &taken == next;
      append_branch(is_inverted ? *inverse_predicate(predicate) : predicate, terminator, is_inverted ? other : taken);
      if (!is_inverted) append_jump(other, next);
      return;
    }
    case TerminatorOp::Switch: return append_table_jump(terminator);
    default: throw std::logic_error("AsmPrinter: no RV32I instruction executes the terminator");
    }
  }

  // The tested value must be the offset of an entry in the table.
  void append_table_jump(const Terminator &terminator) {
    asmb::Context &ctx = _streamer.context();
    const std::size_t count = std::ranges::max(terminator.case_values) / word_bytes + 1;
    const auto label = [&](const BlockCall &successor) { return _labels[successor.block->id]; };
    JumpTable table{ctx.local_symbol(), std::vector(count, label(terminator.successors[0]))};
    for (std::size_t i = 0; i < terminator.case_values.size(); ++i)
      table.targets[terminator.case_values[i] / word_bytes] = label(terminator.successors[i + 1]);

    const u8 address = number(scratch);
    const auto part = [&](std::string_view modifier) {
      return asmb_riscv::modified_symbol(ctx, modifier, *table.label, 0);
    };
    _streamer.append_instruction({.op = RvOp::LUI, .rd = address, .imm = part("%hi")});
    _streamer.append_instruction({.op = RvOp::ADD, .rd = address, .rs1 = address, .rs2 = number(terminator.arg)});
    _streamer.append_instruction({.op = RvOp::LW, .rd = address, .rs1 = address, .imm = part("%lo")});
    _streamer.append_instruction({.op = RvOp::JALR, .rs1 = address, .imm = immediate(0)});
    _jump_tables.push_back(std::move(table));
  }

  void append_branch(Predicate predicate, const Terminator &terminator, const Block &target) {
    const RvOp op = find_row(branch_rows, [&](const BranchRow &row) { return row.predicate == predicate; }).op;
    _streamer.append_instruction(
        {.op = op, .rs1 = number(terminator.arg), .rs2 = number(terminator.rhs), .imm = label_of(target)});
  }
  void append_jump(const Block &target, const Block *next) {
    if (&target != next) _streamer.append_instruction({.op = RvOp::JAL, .imm = label_of(target)});
  }
  asmb::Operand label_of(const Block &block) const {
    return asmb::SymbolReference{.target = {.symbol = _labels[block.id]}, .size = 4};
  }

  const Function &_fn;
  const Module &_module;
  asmb::Streamer<asmb_riscv::Instruction> &_streamer;
  // Indexed by Block::id. Null for the entry block.
  std::vector<core::symbol::Entry *> _labels;
  std::vector<JumpTable> _jump_tables;
};
} // namespace

std::vector<JumpTable> append_function(const Function &fn, const Module &module,
                                       asmb::Streamer<asmb_riscv::Instruction> &streamer) {
  if (fn.section.name) unsupported("a function in a non-default section");
  append_label(streamer, module.subtarget.layout, module.names.text(fn.name), fn.linkage);
  return AsmPrinter(fn, module, streamer).append_function();
}

void append_jump_tables(asmb::StreamerBase &streamer, std::span<const JumpTable> tables) {
  if (tables.empty()) return;
  streamer.append_section(".rodata", {.r = true});
  const asmb::Immediate alignment{.value = word_bytes, .size = word_bytes};
  streamer.allocate_line<AlignDirective>(AlignDirective::Which::ByteCount, alignment);
  for (const auto &[label, targets] : tables) {
    streamer.append_label(label);
    for (core::symbol::Entry *target : targets)
      streamer.append_data(LiteralDirective::Which::Byte4,
                           asmb::SymbolReference{.target = {.symbol = target}, .size = word_bytes});
  }
  streamer.append_section(".text", {.r = true, .x = true});
}

} // namespace pepp::tc::backend::riscv
