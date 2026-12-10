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
#include "core/sim/cores/cpu/pep/pep_uarch.hpp"
#include <array>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>
#include "core/math/bitmanip/copy.hpp"
#include "core/sim/cores/cpu/pep/pep_alu.hpp"
#include "core/sim/cores/cpu/pep/pep_hidden.hpp"
#include "core/sim/cores/cpu/pep/pep_register_rows.hpp"
#include "core/sim/system.hpp"
#include "core/sim/systemparser.hpp"

namespace {
using namespace pep::uarch;

constexpr u8 set_csr(u8 status, StatusPosition bit, bool value) {
  return static_cast<u8>(value ? status | csr_mask(bit) : status & ~csr_mask(bit));
}

// Used inside callback to System::make_deferred() to create a bank of registers or CSRs.
Dense *make_bank(System *sys, Device::ID parent, const char *basename, u8 size) {
  Dense::Configuration cfg;
  cfg.basename = basename;
  cfg.compatible = Dense::compatible;
  cfg.skip_serialize = true;
  cfg.span = AddressSpan(0, size - 1);
  return sys->make_device<Dense>(parent, cfg);
}

Device *create_pepucode(const nlohmann::json &self, System *sys, Device *par) {
  PepMicroCPU::Configuration cfg;
  try {
    parse_standard_fields(self, cfg);
    if (cfg.basename.empty()) throw ParsingError("PepMicroCPU must have a basename");
    if (!self.contains("target") || self["target"].is_null()) throw ParsingError("PepMicroCPU must have a target");
    cfg.target = self["target"].get<std::string>();
    if (!self.contains("clock") || self["clock"].is_null()) throw ParsingError("PepMicroCPU must have a clock");
    cfg.clock = self["clock"].get<std::string>();
    if (self.contains("isa") && !self["isa"].is_null()) {
      auto isa_str = self["isa"].get<std::string>();
      auto isa_opt = pep::isa_from_string(isa_str);
      if (!isa_opt || *isa_opt == PepMicroCPU::ISA::Pep8) throw ParsingError("PepMicroCPU: unsupported ISA " + isa_str);
      cfg.isa = *isa_opt;
    }
    if (self.contains("data_bus_bytes") && !self["data_bus_bytes"].is_null()) {
      const auto bytes = as_u8(self["data_bus_bytes"]);
      if (bytes != 1 && bytes != 2) throw ParsingError("PepMicroCPU: data_bus_bytes must be 1 or 2");
      cfg.data_bus_bytes = bytes;
    }
  } catch (const nlohmann::json::type_error &e) {
    throw ParsingError("Failed to parse PepMicroCPU: " + std::string(e.what()));
  }
  return sys->make_device<PepMicroCPU>(par, cfg, sys);
}

void prefill_pepucode(nlohmann::json &obj) {
  obj["compatible"] = PepMicroCPU::compatible;
  obj["basename"];
  obj["target"];
  obj["clock"];
  obj["isa"] = std::string(pep::to_string(PepMicroCPU::ISA::Pep10));
  obj["data_bus_bytes"] = 1;
}

void serialize_pepucode(nlohmann::json &obj, const System *sys, const Device *self) {
  auto casted = dynamic_cast<const PepMicroCPU *>(self);
  if (!casted) throw std::logic_error("serialize_pepucode called on non-PepMicroCPU device");
  obj["compatible"] = PepMicroCPU::compatible;
  obj["basename"] = casted->config().basename;
  obj["target"] = casted->casted_config().target;
  obj["clock"] = casted->casted_config().clock;
  obj["isa"] = std::string(pep::to_string(casted->casted_config().isa));
  obj["data_bus_bytes"] = casted->casted_config().data_bus_bytes;
}
} // namespace

PepMicroCPU::PepMicroCPU(Configuration cfg, System *sys) : _config(std::move(cfg)) {
  _desc = datapath_of(_config.isa, _config.data_bus_bytes);
  if (!_desc) throw std::logic_error("PepMicroCPU: unsupported ISA or data bus width");
  _op_data = Operation(Operation::Type::Standard, Operation::Kind::data, _config.id);
  _port = make_memory_port(*_desc, _op_data);
  _control = std::make_unique<IncrementingControl>(_op_data);

  _regs.rows = bank_rows();
  _csrs.rows = {status_row()};
  _hidden.rows = hidden_rows(_config.data_bus_bytes);
  const std::array<std::tuple<const char *, u8, Bank PepMicroCPU::*>, 3> banks{{
      {"regs", bank_bytes, &PepMicroCPU::_regs},
      {"csrs", 1, &PepMicroCPU::_csrs},
      {"hidden", hidden_bytes, &PepMicroCPU::_hidden},
  }};
  for (const auto &[basename, size, member] : banks) {
    auto ctor = [basename, size, member](System *system, Device::ID parent) {
      auto &bank = dynamic_cast<PepMicroCPU *>(system->find_by_id(parent))->*member;
      bank.dense = make_bank(system, parent, basename, size);
    };
    sys->make_deferred(DeferredDevice{.parent = _config.id, .ctor = ctor});
  }
}

void PepMicroCPU::initialize(System *sys) {
  auto dev = sys->find_relative(_config.target, _config.fullname);
  if (!dev) throw std::runtime_error("PepMicroCPU: could not find target device " + _config.target);
  _target = dev->capability<Target>();
  if (!_target) throw std::runtime_error("PepMicroCPU: device " + _config.target + " is not a memory target");
  auto clk_dev = sys->find_relative(_config.clock, _config.fullname);
  if (!clk_dev) throw std::runtime_error("PepMicroCPU: could not find clock device " + _config.clock);
  auto *clk = clk_dev->capability<ClockSource>();
  if (!clk) throw std::runtime_error("PepMicroCPU: device " + _config.clock + " is not a clock source");
  set_clock_source(clk);
  // Must find exactly one pwrOff, so that halting writes the register watched by the clock.
  const auto pwroff = sys->find_all("pwrOff");
  if (pwroff.size() != 1) throw std::logic_error("PepMicroCPU: halting needs exactly one pwrOff device");
  _pwroff = pwroff.front()->capability<Target>();
  if (!_pwroff) throw std::logic_error("PepMicroCPU: pwrOff is not a memory target");

  auto *scan = sys->register_scan();
  for (auto *bank : {&_regs, &_csrs, &_hidden}) {
    bank->refs.clear();
    for (auto &row : bank->rows) {
      row.target = bank->dense->id();
      bank->refs.push_back(scan->expose(row));
    }
  }
}

void PepMicroCPU::set_control_store(std::vector<ControlWord> words) {
  _control->set_control_store(std::move(words));
  write_micro_pc(*_hidden.dense, 0, _op_data);
}

u16 PepMicroCPU::micro_pc() const { return read_micro_pc(*_hidden.dense, _op_data); }

void PepMicroCPU::reset() {
  _status = CycleStatus::Ok;
  _regs.dense->clear(0);
  _csrs.dense->clear(0);
  _hidden.dense->clear(0);
  for (u8 offset = 0; offset < bank_bytes; offset++)
    if (const auto value = initial_value_for(_config.isa, offset))
      (void)_regs.dense->write(offset, {&*value, 1}, _op_data);
}

const Device::Configuration &PepMicroCPU::config() const { return _config; }

const PepMicroCPU::Configuration &PepMicroCPU::casted_config() const { return _config; }

const Device::ID PepMicroCPU::id() const { return _config.id; }

Device::Type PepMicroCPU::type() const {
  using namespace bits;
  using T = Device::Type;
  return T::ClockSink | T::Traceable | T::MemoryInitiator;
}

std::unique_ptr<DeviceSerializer> PepMicroCPU::serializer() const { return make_serializer(); }

std::unique_ptr<DeviceSerializer> PepMicroCPU::make_serializer() {
  DeviceSerializer s{.parser = create_pepucode,
                     .prefill = prefill_pepucode,
                     .serialize = serialize_pepucode,
                     .compatible = PepMicroCPU::compatible};
  return std::make_unique<DeviceSerializer>(std::move(s));
}

u8 PepMicroCPU::read_register(u8 offset) const {
  u8 ret = 0;
  (void)_regs.dense->read(offset, {&ret, 1}, _op_data);
  return ret;
}

u8 PepMicroCPU::read_packed_csr() const {
  u8 ret = 0;
  (void)_csrs.dense->read(0, {&ret, 1}, _op_data);
  return ret;
}

void PepMicroCPU::write_packed_csr(u8 value) { (void)_csrs.dense->write(0, {&value, 1}, _op_data); }

void PepMicroCPU::clock_tick(PulseIndex, u64) {
  if (_status != CycleStatus::Ok) return;
  // Create a single record for the entire cycle
  trace::Recorder::Instruction record(_trace, _may_trace);
  // TODO: when function signature changes, use that tick offset instead of this placeholder.
  record.tick(1);
  if (const auto *word = _control->current(*_hidden.dense)) execute(*word);
  // Running past the end of the control store powers off the CPU, as STOP does.
  if (_status == CycleStatus::Ok && !_control->current(*_hidden.dense)) (void)_pwroff->write<u8>(0, 1, _op_data);
  record.commit();
}

void PepMicroCPU::execute(const ControlWord &word) {
  // Every input below is read before any state changes.
  const u8 a = read_register(word.get(Signal::A)), b = read_register(word.get(Signal::B));
  const u8 csr = read_packed_csr();
  const bool carry_in = csr & csr_mask(word.get(Signal::CSMux) == 0 ? StatusPosition::C : StatusPosition::S);
  const u8 a_in = word.get(Signal::AMux) == 1 ? a : _port->amux_input(word, *_hidden.dense);
  const auto alu = evaluate_alu(static_cast<AluFunction>(word.get(Signal::ALU)), a_in, b, carry_in);

  const u8 c_bus = word.get(Signal::CMux) == 0 ? csr & nzvc_mask : alu.value;

  _status = _port->clock(word, a, b, c_bus, *_hidden.dense, *_target);

  u8 next_csr = csr;
  if (word.get(Signal::NCk)) next_csr = set_csr(next_csr, StatusPosition::N, alu.n);
  if (word.get(Signal::ZCk)) {
    const bool old_z = csr & csr_mask(StatusPosition::Z);
    next_csr = set_csr(next_csr, StatusPosition::Z, alu.z && (word.get(Signal::AndZ) == 0 || old_z));
  }
  if (word.get(Signal::VCk)) next_csr = set_csr(next_csr, StatusPosition::V, alu.v);
  if (word.get(Signal::CCk)) next_csr = set_csr(next_csr, StatusPosition::C, alu.c);
  if (word.get(Signal::SCk)) next_csr = set_csr(next_csr, StatusPosition::S, alu.c);
  if (next_csr != csr) write_packed_csr(next_csr);

  if (const u8 dest = word.get(Signal::C); word.get(Signal::LoadCk) && dest < first_constant_offset)
    (void)_regs.dense->write(dest, {&c_bus, 1}, _op_data);

  _control->advance(*_hidden.dense);
}

void PepMicroCPU::set_clock_source(const ClockSource *src) { _clk = src; }

const ClockSource *PepMicroCPU::clock_source() const { return _clk; }

void PepMicroCPU::set_recorder(const trace::Recorder &recorder) { _trace = recorder; }

bool PepMicroCPU::can_generate_traces() const { return true; }

bool PepMicroCPU::traced() const { return _may_trace; }

void PepMicroCPU::on_traced_changed(bool enabled) { _may_trace = enabled; }

void PepMicroCPU::trace(bool enabled) {
  // The CPU is not itself a Target and it holds no state to record, so delegate to the child devices.
  _trace.set_traced(enabled);
  if (_regs.dense) _regs.dense->trace(enabled);
  if (_csrs.dense) _csrs.dense->trace(enabled);
  if (_hidden.dense) _hidden.dense->trace(enabled);
}
