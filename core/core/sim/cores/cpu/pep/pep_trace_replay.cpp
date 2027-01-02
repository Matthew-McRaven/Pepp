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

#include "core/sim/cores/cpu/pep/pep_trace_replay.hpp"
#include <concepts>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/enums.hpp"
#include "core/math/bitmanip/span.hpp"
#include "core/sim/cores/cpu/pep/pep_isa.hpp"
#include "core/sim/debugger/tvm_apply_backend.hpp"

namespace {
class ReplayBackend final : public tvm::TraceApplyBackend {
public:
  ReplayBackend(std::shared_ptr<pepp::bts::BufferManager> mgr, tvm::TraceBuffer &tb, const PepRegisterBank &registers)
      : TraceApplyBackend(std::move(mgr), nullptr, &tb), _is_ref(registers.ref(pep::Register::IS)),
        _pc_ref(registers.ref(pep::Register::PC)), _is(registers.read_is()), _pc(registers.read_pc()) {}

  u8 read_is() const { return _is; }
  u16 read_pc() const { return _pc; }

  void on_deltareg(tvm::MachineState &state, const tvm::DecodedOp::DeltaReg &op) override {
    if (op.reg.reg == _is_ref.reg) replay(state, op, _is);
    else if (op.reg.reg == _pc_ref.reg) replay(state, op, _pc);
  }
  void on_deltamem(tvm::MachineState &, const tvm::DecodedOp::DeltaMem &) override {}
  void on_cmpmem(tvm::MachineState &, const tvm::DecodedOp::CmpMem &) override {}
  void on_clrmem(tvm::MachineState &, const tvm::DecodedOp::ClrMem &) override {}
  void on_cmpreg(tvm::MachineState &, const tvm::DecodedOp::CmpReg &) override {}
  void on_clrreg(tvm::MachineState &, const tvm::DecodedOp::ClrReg &) override {}
  void on_traddr(tvm::MachineState &, const tvm::DecodedOp::TRADDR &) override {}
  void on_mmio(tvm::MachineState &, const tvm::DecodedOp::MMIO &) override {}
  void on_movmem2reg(tvm::MachineState &, const tvm::DecodedOp::MovMem2Reg &) override {}
  void on_loadsegment(tvm::MachineState &, const tvm::DecodedOp::LoadSegment &) override {}

private:
  // The CPU records a change of 1 to 3 in PC as an addition and any other change as an XOR.
  template <std::unsigned_integral I>
  void replay(tvm::MachineState &state, const tvm::DecodedOp::DeltaReg &op, I &value) {
    const auto payload = _mgr->find(pepp::bts::Buffer::ID{op.data.hi});
    if (!payload || std::size_t{op.data.lo} + op.size > payload->span().size())
      return state.hard_stop(tvm::StopCause::InvalidDBuffer);
    const bits::span<const u8> data = payload->span().subspan(op.data.lo, op.size);
    if (op.kind == tvm::Delta::Xor) value ^= bits::memcpy_endian<I>(data, bits::Order::LittleEndian);
    else if (op.kind == tvm::Delta::Add) value += static_cast<I>(signed_le(data));
    else state.hard_stop(tvm::StopCause::Unimplemented);
  }

  RegisterScan::RegisterRef _is_ref, _pc_ref;
  u8 _is;
  u16 _pc;
};
} // namespace

PepTraceReplay::PepTraceReplay(const PepISA3CPU &cpu, tvm::TraceBuffer &tb,
                               std::shared_ptr<pepp::bts::BufferManager> mgr)
    : _interpreter(mgr, std::make_unique<ReplayBackend>(mgr, tb, *cpu.registers())) {}

void PepTraceReplay::run(tvm::ProgramLocation record) {
  _interpreter.run(record, tvm::RegisterRetention::None);
  if (_interpreter.csrs().F)
    throw std::runtime_error("PepTraceReplay: replaying a record stopped the machine with cause " +
                             std::to_string(bits::to_underlying(_interpreter.stop_cause())));
}

u8 PepTraceReplay::read_is() const { return static_cast<const ReplayBackend &>(_interpreter.backend()).read_is(); }

u16 PepTraceReplay::read_pc() const { return static_cast<const ReplayBackend &>(_interpreter.backend()).read_pc(); }
