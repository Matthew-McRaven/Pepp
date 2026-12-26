/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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
#include "core/sim/cores/cpu/pep/pep_instruction_histogram.hpp"
#include <stdexcept>
#include <string>
#include <utility>
#include "core/math/bitmanip/enums.hpp"
#include "core/sim/cores/cpu/pep/pep_isa.hpp"
#include "core/sim/debugger/tvm_apply_backend.hpp"

namespace {
// A backend that replays a trace's writes to IS into a private copy.
class OpcodeBackend final : public tvm::TraceApplyBackend {
public:
  OpcodeBackend(std::shared_ptr<pepp::bts::BufferManager> mgr, tvm::TraceBuffer &tb, const PepRegisterBank &registers)
      : TraceApplyBackend(std::move(mgr), nullptr, &tb), _is_ref(registers.ref(pep::Register::IS)),
        _is(registers.read_is()) {}

  u8 read_is() const { return _is; }

  void on_deltareg(tvm::MachineState &state, const tvm::DecodedOp::DeltaReg &op) override {
    if (op.reg.reg != _is_ref.reg) return;
    else if (op.kind != tvm::Delta::Xor) return state.hard_stop(tvm::StopCause::Unimplemented);
    const auto payload = _mgr->find(pepp::bts::Buffer::ID{op.data.hi});
    if (!payload || op.data.lo >= payload->span().size()) return state.hard_stop(tvm::StopCause::InvalidDBuffer);
    _is ^= payload->span()[op.data.lo];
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
  RegisterScan::RegisterRef _is_ref;
  u8 _is;
};

// Returns the ISA tables of an initialized processor.
const pep::ISADescription &isa_description(const PepISA3CPU &cpu) {
  const auto *isa = cpu.isa_description();
  if (!isa) throw std::logic_error("PepInstructionHistogram: ISA description requested before initialize()");
  return *isa;
}
} // namespace

PepInstructionHistogram::PepInstructionHistogram(const PepISA3CPU &cpu, tvm::TraceBuffer &tb,
                                                 std::shared_ptr<pepp::bts::BufferManager> mgr, u32 max_length)
    : _isa(isa_description(cpu)), _interpreter(mgr, std::make_unique<OpcodeBackend>(mgr, tb, *cpu.registers())),
      _window(max_length) {}

void PepInstructionHistogram::add(const tvm::TraceBuffer::CursorRange &range) {
  const auto &backend = static_cast<const OpcodeBackend &>(_interpreter.backend());
  // Run records one by one, since run_each() offers no hook between them.
  for (const auto location : range) {
    _interpreter.run(location, tvm::RegisterRetention::None);
    if (_interpreter.csrs().F)
      throw std::runtime_error("PepInstructionHistogram: replaying a record stopped the machine with cause " +
                               std::to_string(bits::to_underlying(_interpreter.stop_cause())));
    const u8 is = backend.read_is();
    _window.push(is);
    _histogram.add(_window.newest_first());
    if (pep::is_control_transfer((*_isa.opcodes)[is].opcode)) _window.clear();
  }
}
