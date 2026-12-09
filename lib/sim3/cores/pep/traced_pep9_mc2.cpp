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
#include "traced_pep9_mc2.hpp"
#include <algorithm>
#include <array>
#include "core/arch/pep/uarch/pep.hpp"
#include "core/arch/pepx/uarch/pep10.hpp"
#include "core/arch/pepx/uarch/pep9.hpp"
#include "core/math/bitmanip/copy.hpp"
#include "core/math/bitmanip/span.hpp"

namespace {
using pep::uarch::Signal;
sim::api2::memory::Operation gs_d = {
    .type = sim::api2::memory::Operation::Type::Application,
    .kind = sim::api2::memory::Operation::Kind::data,
};
sim::api2::memory::Operation rw_d = {
    .type = sim::api2::memory::Operation::Type::Standard,
    .kind = sim::api2::memory::Operation::Kind::data,
};

consteval u8 status_bit(std::string_view name) {
  for (u8 index = 0; index < pep::uarch::status_bits_with_s.size(); index++)
    if (pep::uarch::status_bits_with_s[index] == name) return index;
  throw "Unknown status bit";
}
constexpr u8 n_bit = status_bit("N"), z_bit = status_bit("Z"), v_bit = status_bit("V"), c_bit = status_bit("C"),
             s_bit = status_bit("S");

constexpr u8 mara_offset = pep::uarch::one_byte_hidden[0].offset, marb_offset = pep::uarch::one_byte_hidden[1].offset;
constexpr u8 mdr_offset = pep::uarch::one_byte_hidden[2].offset;
constexpr u8 mdre_offset = pep::uarch::two_byte_hidden[2].offset, mdro_offset = pep::uarch::two_byte_hidden[3].offset;


// Bytes spanned by a bank of registers.
u8 bank_size(std::span<const pep::uarch::BankRegister> registers) {
  u8 ret = 0;
  for (const auto &reg : registers) ret = std::max<u8>(ret, reg.offset + reg.byte_width);
  return ret;
}

// The offset of the first read-only register, which LoadCk must not overwrite.
u8 first_constant_offset(std::span<const pep::uarch::BankRegister> registers) {
  for (const auto &reg : registers)
    if (reg.constant) return reg.offset;
  return bank_size(registers);
}

// Advance to the next memory cycle, wrapping the last cycle to 1.
u8 next_memory_cycle(u8 cycle, u8 memory_cycles) { return (cycle % memory_cycles) + 1; }

struct alu_result {
  bool n = false, z = false, v = false, c = false;
  u8 value = 0;
};
} // namespace

targets::pep9::mc2::BaseCPU::BaseCPU(sim::api2::device::Descriptor device, sim::api2::device::IDGenerator gen,
                                     const pep::uarch::Description &datapath)
    : _datapath(&datapath), _device(device),
      _bankRegs({.id = gen(), .baseName = "regs", .fullName = _device.fullName + "/regs"},
                sim::api2::memory::AddressSpan<u8>(0, bank_size(datapath.registers) - 1)),
      _hiddenRegs({.id = gen(), .baseName = "hidden", .fullName = _device.fullName + "/hidden"},
                  sim::api2::memory::AddressSpan<u8>(0, bank_size(datapath.hidden) - 1)),
      _csrs({.id = gen(), .baseName = "csrs", .fullName = _device.fullName + "/csrs"},
            sim::api2::memory::AddressSpan<u8>(0, static_cast<u8>(datapath.status_bits.size() - 1))) {}

targets::pep9::mc2::BaseCPU::~BaseCPU() = default;

sim::api2::memory::Target<u8> *targets::pep9::mc2::BaseCPU::bankRegs() { return &_bankRegs; }

sim::api2::memory::Target<u8> *targets::pep9::mc2::BaseCPU::hiddenRegs() { return &_hiddenRegs; }

sim::api2::memory::Target<u8> *targets::pep9::mc2::BaseCPU::csrs() { return &_csrs; }

sim::api2::device::Descriptor targets::pep9::mc2::BaseCPU::device() const { return _device; }

const pep::uarch::Description &targets::pep9::mc2::BaseCPU::datapath() const { return *_datapath; }

void targets::pep9::mc2::BaseCPU::init() { _status = Status::Ok; }

void targets::pep9::mc2::BaseCPU::setConstantRegisters(pepp::Architecture which) {
  std::span<const pep::uarch::BankRegister> registers;
  switch (which) {
  case pepp::Architecture::PEP9: registers = pep::pep9::bank_registers; break;
  case pepp::Architecture::PEP10: registers = pep::pep10::bank_registers; break;
  default: return;
  }
  for (const auto &reg : registers) {
    if (!reg.constant) continue;
    std::array<u8, 4> bytes{};
    bits::memcpy_endian({bytes.data(), reg.byte_width}, bits::Order::BigEndian, *reg.constant);
    (void)_bankRegs.write(reg.offset, {bytes.data(), reg.byte_width}, rw_d);
  }
}

targets::pep9::mc2::BaseCPU::Status targets::pep9::mc2::BaseCPU::status() const { return _status; }

void targets::pep9::mc2::BaseCPU::resetMicroPC() { _microPC = 0; }

u16 targets::pep9::mc2::BaseCPU::microPC() const noexcept { return _microPC; }

u8 targets::pep9::mc2::BaseCPU::memoryCycle() const noexcept { return memStatus.onCycle; }

void targets::pep9::mc2::BaseCPU::setMicrocode(std::vector<pep::uarch::ControlWord> code) {
  _microcode = std::move(code);
}

std::span<const pep::uarch::ControlWord> targets::pep9::mc2::BaseCPU::microcode() const { return _microcode; }

void targets::pep9::mc2::BaseCPU::applyPreconditions(std::span<const pep::ucode::Test> tests) {
  std::array<u8, 4> bytes{};
  for (const auto &test : tests) {
    if (const auto mem = std::get_if<pep::ucode::MemoryTest>(&test)) {
      bits::memcpy_endian({bytes.data(), mem->size}, bits::Order::BigEndian, mem->value);
      (void)_memory->write(mem->address, {bytes.data(), mem->size}, gs_d);
    } else if (const auto reg = std::get_if<pep::ucode::RegisterTest>(&test)) {
      bits::memcpy_endian({bytes.data(), reg->reg->byte_width}, bits::Order::BigEndian, reg->value);
      (void)_bankRegs.write(reg->reg->offset, {bytes.data(), reg->reg->byte_width}, gs_d);
    } else if (const auto status = std::get_if<pep::ucode::StatusTest>(&test)) {
      const u8 value = status->value ? 1 : 0;
      (void)_csrs.write(status->bit, {&value, 1}, gs_d);
    }
  }
}

std::vector<bool> targets::pep9::mc2::BaseCPU::testPostconditions(std::span<const pep::ucode::Test> tests) {
  std::vector<bool> ret;
  ret.reserve(tests.size());
  std::array<u8, 4> actual{}, expected{};
  for (const auto &test : tests) {
    if (const auto mem = std::get_if<pep::ucode::MemoryTest>(&test)) {
      bits::memcpy_endian({expected.data(), mem->size}, bits::Order::BigEndian, mem->value);
      (void)_memory->read(mem->address, {actual.data(), mem->size}, gs_d);
      ret.push_back(std::equal(actual.begin(), actual.begin() + mem->size, expected.begin()));
    } else if (const auto reg = std::get_if<pep::ucode::RegisterTest>(&test)) {
      bits::memcpy_endian({expected.data(), reg->reg->byte_width}, bits::Order::BigEndian, reg->value);
      (void)_bankRegs.read(reg->reg->offset, {actual.data(), reg->reg->byte_width}, gs_d);
      ret.push_back(std::equal(actual.begin(), actual.begin() + reg->reg->byte_width, expected.begin()));
    } else if (const auto status = std::get_if<pep::ucode::StatusTest>(&test)) {
      (void)_csrs.read(status->bit, {actual.data(), 1}, gs_d);
      ret.push_back((actual[0] != 0) == status->value);
    }
  }
  return ret;
}

const sim::api2::tick::Source *targets::pep9::mc2::BaseCPU::getSource() { return _clock; }

void targets::pep9::mc2::BaseCPU::setSource(sim::api2::tick::Source *clock) { _clock = clock; }

sim::api2::tick::Result targets::pep9::mc2::BaseCPU::clock(sim::api2::tick::Type) {
  sim::api2::tick::Result ret;
  if (_microPC >= _microcode.size()) {
    _status = Status::Halted;
    ret.pause = true;
    return ret;
  }
  step(_microcode[_microPC++]);
  if (_microPC == _microcode.size()) _status = Status::Halted;
  else if (_dbg) _dbg->bps->notifyPCChanged(_microPC);
  ret.pause = _status != Status::Ok;
  return ret;
}

void targets::pep9::mc2::BaseCPU::trace(bool enabled) {
  if (_tb) _tb->trace(_device.id, enabled);
  _bankRegs.trace(enabled);
  _hiddenRegs.trace(enabled);
  _csrs.trace(enabled);
}

void targets::pep9::mc2::BaseCPU::setBuffer(sim::api2::trace::Buffer *tb) {
  _tb = tb;
  _bankRegs.setBuffer(tb);
  _hiddenRegs.setBuffer(tb);
  _csrs.setBuffer(tb);
}

bool targets::pep9::mc2::BaseCPU::analyze(sim::api2::trace::PacketIterator, sim::api2::trace::Direction) {
  // TODO: update micropc
  return false;
}

void targets::pep9::mc2::BaseCPU::setTarget(sim::api2::memory::Target<u16> *target, void *) { _memory = target; }

void targets::pep9::mc2::BaseCPU::setDebugger(pepp::debug::Debugger *debugger) { _dbg = debugger; }

void targets::pep9::mc2::BaseCPU::clearDebugger() { _dbg = nullptr; }

u8 targets::pep9::mc2::BaseCPU::readReg(u8 reg) {
  u8 ret = 0;
  (void)_bankRegs.read(reg, {&ret, 1}, rw_d);
  return ret;
}

void targets::pep9::mc2::BaseCPU::writeReg(u8 reg, u8 val) { (void)_bankRegs.write(reg, {&val, 1}, rw_d); }

u8 targets::pep9::mc2::BaseCPU::readHidden(u8 reg) {
  u8 ret = 0;
  (void)_hiddenRegs.read(reg, {&ret, 1}, rw_d);
  return ret;
}

void targets::pep9::mc2::BaseCPU::writeHidden(u8 reg, u8 val) { (void)_hiddenRegs.write(reg, {&val, 1}, rw_d); }

bool targets::pep9::mc2::BaseCPU::readCSR(u8 bit) {
  u8 ret = 0;
  (void)_csrs.read(bit, {&ret, 1}, rw_d);
  return ret;
}

void targets::pep9::mc2::BaseCPU::writeCSR(u8 bit, bool val) {
  u8 tmp = val ? 1 : 0;
  (void)_csrs.write(bit, {&tmp, 1}, rw_d);
}

targets::pep9::mc2::CPUByteBus::CPUByteBus(sim::api2::device::Descriptor device, sim::api2::device::IDGenerator gen)
    : BaseCPU(device, gen, pep::pep9::one_byte_datapath) {}

void targets::pep9::mc2::CPUByteBus::step(const pep::uarch::ControlWord &code) {
  u8 A = readReg(code.get(Signal::A)), B = readReg(code.get(Signal::B)), MDR = readHidden(mdr_offset), c_out = 0;
  bool c_in = code.get(Signal::CSMux) == 0 ? readCSR(c_bit) : readCSR(s_bit);
  u16 MAR = (readHidden(mara_offset) << 8) | readHidden(marb_offset);
  u8 memtemp[1] = {0};

  const u8 a_in = code.get(Signal::AMux) == 0 ? MDR : A;
  alu_result alu;
  alu.value =
      pepp::tc::arch::detail::pep9_1byte::computeALU(code.get(Signal::ALU), a_in, B, c_in, alu.n, alu.z, alu.v, alu.c);

  if (code.get(Signal::MemWrite)) {
    memtemp[0] = MDR;
    // Done pre-increment to avoid dealing with wrapping.
    if (memStatus.onCycle == _datapath->memory_cycles - 1) _memory->write(MAR, {memtemp, 1}, rw_d);
    memStatus.onCycle = next_memory_cycle(memStatus.onCycle, _datapath->memory_cycles);
  } else if (code.get(Signal::MemRead)) {
    if (memStatus.onCycle == _datapath->memory_cycles - 1) _memory->read(MAR, {memtemp, 1}, rw_d);
    memStatus.onCycle = next_memory_cycle(memStatus.onCycle, _datapath->memory_cycles);
  } else memStatus.onCycle = 0;

  if (code.get(Signal::MARCk)) {
    if (memStatus.onCycle != 0) _status = Status::ChangedAddress;
    else writeHidden(mara_offset, A), writeHidden(marb_offset, B);
  }
  if (code.get(Signal::NCk)) writeCSR(n_bit, alu.n);
  if (code.get(Signal::ZCk)) writeCSR(z_bit, alu.z && (code.get(Signal::AndZ) == 0 || readCSR(z_bit)));
  if (code.get(Signal::VCk)) writeCSR(v_bit, alu.v);
  if (code.get(Signal::CCk)) writeCSR(c_bit, alu.c);
  if (code.get(Signal::SCk)) writeCSR(s_bit, alu.c);
  if (code.get(Signal::CMux) == 0) {
    c_out = readCSR(n_bit) ? 0x8 : 0;
    c_out |= readCSR(z_bit) ? 0x4 : 0;
    c_out |= readCSR(v_bit) ? 0x2 : 0;
    c_out |= readCSR(c_bit) ? 0x1 : 0;
  } else c_out = alu.value;
  if (code.get(Signal::MDRCk) && code.get(Signal::MDRMux) == 1) {
    // TODO: validate that I chose the right cycle number
    if (memStatus.onCycle > 1) _status = Status::ChangedData;
    writeHidden(mdr_offset, c_out);
  } else if (code.get(Signal::MDRCk)) {
    if (memStatus.onCycle == _datapath->memory_cycles) writeHidden(mdr_offset, memtemp[0]);
    else _status = Status::MemoryTooSoon;
  }
  if (code.get(Signal::LoadCk) && code.get(Signal::C) < first_constant_offset(_datapath->registers))
    writeReg(code.get(Signal::C), c_out);
}

targets::pep9::mc2::CPUWordBus::CPUWordBus(sim::api2::device::Descriptor device, sim::api2::device::IDGenerator gen)
    : BaseCPU(device, gen, pep::pep9::two_byte_datapath) {}

void targets::pep9::mc2::CPUWordBus::step(const pep::uarch::ControlWord &code) {
  u8 A = readReg(code.get(Signal::A)), B = readReg(code.get(Signal::B)), MDRE = readHidden(mdre_offset),
     MDRO = readHidden(mdro_offset), c_out = 0, a_in = 0;
  bool c_in = code.get(Signal::CSMux) == 0 ? readCSR(c_bit) : readCSR(s_bit);
  u16 MAR = ((readHidden(mara_offset) << 8) | readHidden(marb_offset)) & ~0x01; // Mask to even address
  u8 memtemp[2] = {0, 0};

  if (code.get(Signal::AMux) == 0) a_in = code.get(Signal::EOMux) == 0 ? MDRE : MDRO;
  else a_in = A;
  alu_result alu;
  alu.value =
      pepp::tc::arch::detail::pep9_1byte::computeALU(code.get(Signal::ALU), a_in, B, c_in, alu.n, alu.z, alu.v, alu.c);

  if (code.get(Signal::MemWrite)) {
    memtemp[0] = MDRE, memtemp[1] = MDRO;
    // Done pre-increment to avoid dealing with wrapping.
    if (memStatus.onCycle == _datapath->memory_cycles - 1) _memory->write(MAR, {memtemp, 2}, rw_d);
    memStatus.onCycle = next_memory_cycle(memStatus.onCycle, _datapath->memory_cycles);
  } else if (code.get(Signal::MemRead)) {
    if (memStatus.onCycle == _datapath->memory_cycles - 1) _memory->read(MAR, {memtemp, 2}, rw_d);
    memStatus.onCycle = next_memory_cycle(memStatus.onCycle, _datapath->memory_cycles);
  } else memStatus.onCycle = 0;

  if (code.get(Signal::MARCk)) {
    if (memStatus.onCycle != 0) _status = Status::ChangedAddress;
    else if (code.get(Signal::MARMux) == 0) writeHidden(mara_offset, MDRE), writeHidden(marb_offset, MDRO);
    else writeHidden(mara_offset, A), writeHidden(marb_offset, B);
  }
  if (code.get(Signal::NCk)) writeCSR(n_bit, alu.n);
  if (code.get(Signal::ZCk)) writeCSR(z_bit, alu.z && (code.get(Signal::AndZ) == 0 || readCSR(z_bit)));
  if (code.get(Signal::VCk)) writeCSR(v_bit, alu.v);
  if (code.get(Signal::CCk)) writeCSR(c_bit, alu.c);
  if (code.get(Signal::SCk)) writeCSR(s_bit, alu.c);
  if (code.get(Signal::CMux) == 0) {
    c_out = readCSR(n_bit) ? 0x8 : 0;
    c_out |= readCSR(z_bit) ? 0x4 : 0;
    c_out |= readCSR(v_bit) ? 0x2 : 0;
    c_out |= readCSR(c_bit) ? 0x1 : 0;
  } else c_out = alu.value;

  if (code.get(Signal::MDRECk) && code.get(Signal::MDREMux) == 1) {
    // TODO: validate that I chose the right cycle number
    if (memStatus.onCycle > 1) _status = Status::ChangedData;
    writeHidden(mdre_offset, c_out);
  } else if (code.get(Signal::MDRECk)) {
    if (memStatus.onCycle == _datapath->memory_cycles) writeHidden(mdre_offset, memtemp[0]);
    else _status = Status::MemoryTooSoon;
  }
  if (code.get(Signal::MDROCk) && code.get(Signal::MDROMux) == 1) {
    // TODO: validate that I chose the right cycle number
    if (memStatus.onCycle > 1) _status = Status::ChangedData;
    writeHidden(mdro_offset, c_out);
  } else if (code.get(Signal::MDROCk)) {
    if (memStatus.onCycle == _datapath->memory_cycles) writeHidden(mdro_offset, memtemp[1]);
    else _status = Status::MemoryTooSoon;
  }

  if (code.get(Signal::LoadCk) && code.get(Signal::C) < first_constant_offset(_datapath->registers))
    writeReg(code.get(Signal::C), c_out);
}
