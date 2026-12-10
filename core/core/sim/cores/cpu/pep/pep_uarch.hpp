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
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "core/arch/pepx/pep_arch.hpp"
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/sim/api/clock.hpp"
#include "core/sim/api/device.hpp"
#include "core/sim/api/memory.hpp"
#include "core/sim/api/trace.hpp"
#include "core/sim/cores/cpu/pep/pep_control.hpp"
#include "core/sim/cores/cpu/pep/pep_memory_port.hpp"
#include "core/sim/cores/cpu/pep/pep_register_rows.hpp"
#include "core/sim/debugger/trace_recorder.hpp"
#include "core/sim/memory/ram/dense.hpp"

// A Pep CPU driven by microcode.
class PepMicroCPU final : public Device, public ClockSink, public Traceable, public Initiator {
public:
  static const inline std::string compatible = "cpu,pep,uarch";
  using ISA = pep::ISA;

  struct Configuration : public Device::Configuration {
    ISA isa = ISA::Pep10;
    // Width of the data bus in bytes. Must be 1 or 2.
    u8 data_bus_bytes = 1;
    // Name of device to use as the target for memory access. Resolved to Target* during initialize().
    std::string target;
    // Name of the clock driving this CPU. Resolved to ClockSource* during initialize().
    std::string clock;
  };
  PepMicroCPU(Configuration cfg, System *sys);
  ~PepMicroCPU() = default;
  PepMicroCPU(PepMicroCPU &&other) noexcept = default;
  PepMicroCPU &operator=(PepMicroCPU &&other) = default;
  PepMicroCPU(const PepMicroCPU &) = delete;
  PepMicroCPU &operator=(const PepMicroCPU &) = delete;

  // Device interface
  void initialize(System *) override;
  // Clears the registers and status, then reloads the constant registers.
  void reset() override;
  const Device::Configuration &config() const override;
  const Configuration &casted_config() const;
  const Device::ID id() const override;
  Device::Type type() const override;
  std::unique_ptr<DeviceSerializer> serializer() const override;
  static std::unique_ptr<DeviceSerializer> make_serializer();

  // ClockSink interface
  // Runs one microinstruction. No-op if status() is not CycleStatus::Ok.
  void clock_tick(PulseIndex idx, u64 tick) override;
  void set_clock_source(const ClockSource *src) override;
  const ClockSource *clock_source() const override;

  // Traceable interface
  void set_recorder(const trace::Recorder &recorder) override;
  bool can_generate_traces() const override;
  bool traced() const override;
  void on_traced_changed(bool enabled) override;
  void trace(bool enabled) override;

  const pep::uarch::Description &description() const { return *_desc; }
  pep::uarch::MemoryPort &memory_port() { return *_port; }
  const pep::uarch::MemoryPort &memory_port() const { return *_port; }
  // Replaces the microcode program and restarts it at index 0. Must run after the system builds its children.
  void set_control_store(std::vector<pep::uarch::ControlWord> words);
  u16 micro_pc() const;
  pep::uarch::ControlSection &control_section() { return *_control; }
  const pep::uarch::ControlSection &control_section() const { return *_control; }

  pep::uarch::CycleStatus status() const { return _status; }
  // One byte per Description::registers offset. Null until the system builds its children.
  Dense *registers() const { return _regs.dense; }
  // Packed into a single byte according to pep::uarch::StatusPosition.
  Dense *csrs() const { return _csrs.dense; }
  // MAR, MDRs, micro-PC, and memory cycle, laid out by pep::uarch::Hidden.
  Dense *hidden() const { return _hidden.dense; }
  Target *target() const { return _target; }

private:
  u8 read_register(u8 offset) const;
  u8 read_packed_csr() const;
  void write_packed_csr(u8 value);
  // Runs one microinstruction and advances the control section.
  void execute(const pep::uarch::ControlWord &word);

  Configuration _config;
  const pep::uarch::Description *_desc = nullptr;
  std::unique_ptr<pep::uarch::MemoryPort> _port;
  std::unique_ptr<pep::uarch::ControlSection> _control;
  pep::uarch::CycleStatus _status = pep::uarch::CycleStatus::Ok;
  trace::Recorder _trace;
  // The Dense storage of one bank and the rows exposed over it. dense is null until the deferred constructor runs.
  struct Bank {
    std::vector<RegisterScan::Register> rows;
    std::vector<RegisterScan::RegisterRef> refs;
    Dense *dense = nullptr;
  };
  Bank _regs, _csrs, _hidden;
  Target *_target = nullptr;
  // Written to halt the CPU. Resolved during initialize().
  Target *_pwroff = nullptr;
  const ClockSource *_clk = nullptr;
  // Mirror of the buffer's traced bit, pushed by TraceBuffer::trace.
  bool _may_trace = true;
  // Override this value once our id is known.
  Operation _op_data = Operation(Operation::Type::Standard, Operation::Kind::data, Device::ID{0});
};
