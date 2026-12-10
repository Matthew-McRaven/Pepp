/*
 * Copyright (c) 2023-2026 J. Stanley Warford, Matthew McRaven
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
#include <span>
#include <vector>
#include "core/arch/pepx/uarch/pep_uarch.hpp"
#include "core/langs/ucode/pep_ir.hpp"
#include "project/architectures.hpp"
#include "sim/debug/debugger.hpp"
#include "sim3/api/traced/memory_target.hpp"
#include "sim3/api/traced/trace_endpoint.hpp"
#include "sim3/subsystems/ram/dense.hpp"

namespace sim::memory {
template <typename Address> class Output;
} // namespace sim::memory

namespace targets::pep9::mc2 {

// Shares logic and data between the 1-byte and 2-byte CPUs.
class BaseCPU : public sim::api2::tick::Recipient,
                public sim::api2::trace::Source,
                public sim::api2::trace::Sink,
                public sim::api2::memory::Initiator<u16> {
public:
  // datapath must outlive the CPU.
  BaseCPU(sim::api2::device::Descriptor device, sim::api2::device::IDGenerator gen,
          const pep::uarch::Description &datapath);
  virtual ~BaseCPU() = 0;
  BaseCPU(BaseCPU &&other) noexcept = default;
  BaseCPU &operator=(BaseCPU &&other) = default;
  BaseCPU(const BaseCPU &) = delete;
  BaseCPU &operator=(const BaseCPU &) = delete;

  sim::api2::memory::Target<u8> *bankRegs();
  sim::api2::memory::Target<u8> *hiddenRegs();
  sim::api2::memory::Target<u8> *csrs();
  sim::api2::device::Descriptor device() const;
  const pep::uarch::Description &datapath() const;
  enum class Status { Ok = 0, Halted, ChangedAddress, ChangedData, MemoryTooSoon };
  // Reset status back to okay. Do not fix registers / memory / etc.
  virtual void init();
  Status status() const;
  void setConstantRegisters(pepp::Architecture which);
  void resetMicroPC();
  u16 microPC() const noexcept;
  // 0 means no memory access, [1-3] are the cycles where access happens.
  // 3 can wrap to 1 with back-to-back accesses.
  u8 memoryCycle() const noexcept;
  void setMicrocode(std::vector<pep::uarch::ControlWord> code);
  std::span<const pep::uarch::ControlWord> microcode() const;
  void applyPreconditions(std::span<const pep::ucode::Test> tests);
  // Returns whether each test passed, in order.
  std::vector<bool> testPostconditions(std::span<const pep::ucode::Test> tests);
  // Execute one control word without advancing the micro PC.
  virtual void step(const pep::uarch::ControlWord &code) = 0;

  // Target interface
  const sim::api2::tick::Source *getSource() override;
  void setSource(sim::api2::tick::Source *) override;
  sim::api2::tick::Result clock(sim::api2::tick::Type currentTick) override;

  // Source interface
  void trace(bool enabled) override;
  void setBuffer(sim::api2::trace::Buffer *tb) override;
  const sim::api2::trace::Buffer *buffer() const override { return _tb; }

  // Sink interface
  bool analyze(sim::api2::trace::PacketIterator iter, sim::api2::trace::Direction) override;

  // Initiator interface
  void setTarget(sim::api2::memory::Target<u16> *target, void *port) override;

  void setDebugger(pepp::debug::Debugger *debugger);
  void clearDebugger();

protected:
  const pep::uarch::Description *_datapath;
  Status _status = Status::Ok;
  u16 _microPC = 0;
  std::vector<pep::uarch::ControlWord> _microcode;
  sim::api2::device::Descriptor _device;
  sim::memory::Dense<u8> _bankRegs, _hiddenRegs, _csrs;
  sim::api2::memory::Target<u16> *_memory;

  sim::api2::tick::Source *_clock = nullptr;
  sim::api2::trace::Buffer *_tb = nullptr;
  pepp::debug::Debugger *_dbg = nullptr;

  u8 readReg(u8 reg);
  void writeReg(u8 reg, u8 val);
  u8 readHidden(u8 reg);
  void writeHidden(u8 reg, u8 val);
  bool readCSR(u8 bit);
  void writeCSR(u8 bit, bool val);

  struct MemoryTransaction {
    u8 onCycle = 0;
  } memStatus;
};

class CPUByteBus : public BaseCPU {
public:
  CPUByteBus(sim::api2::device::Descriptor device, sim::api2::device::IDGenerator gen);
  void step(const pep::uarch::ControlWord &code) override;
};

class CPUWordBus : public BaseCPU {
public:
  CPUWordBus(sim::api2::device::Descriptor device, sim::api2::device::IDGenerator gen);
  void step(const pep::uarch::ControlWord &code) override;
};
} // namespace targets::pep9::mc2
