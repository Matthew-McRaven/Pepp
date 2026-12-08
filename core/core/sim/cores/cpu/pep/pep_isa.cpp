#include "pep_isa.hpp"
#include <fmt/format.h>
#include <array>
#include <nlohmann/json.hpp>
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/asmb/pep9.hpp"
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/arch/pepx/isa/pep9.hpp"
#include "core/ds/string_compare.hpp"
#include "core/sim/cores/cpu/pep/pep_isa_instructions.hpp"
#include "core/sim/debugger/register_scanner.hpp"
#include "core/sim/loader.hpp"
#include "core/sim/memory/io/state.hpp"
#include "core/sim/memory/ram/dense.hpp"
#include "core/sim/system.hpp"
#include "core/sim/systemparser.hpp"

namespace {

static const std::unordered_map<std::string, PepISA3CPU::ISA, pepp::bts::ci_hash, pepp::bts::ci_eq> map_str_to_isa = {
    {"pep8", PepISA3CPU::ISA::Pep8}, {"pep9", PepISA3CPU::ISA::Pep9}, {"pep10", PepISA3CPU::ISA::Pep10}};
std::optional<PepISA3CPU::ISA> string_to_isa(std::string_view str) {
  auto it = map_str_to_isa.find(std::string(str));
  if (it != map_str_to_isa.end()) return it->second;
  return std::nullopt;
}
std::string isa_to_string(PepISA3CPU::ISA isa) {
  for (const auto &[key, value] : map_str_to_isa)
    if (value == isa) return key;
  throw std::runtime_error("Unknown ISA enum value");
}

// Returns nullptr if the ISA has no tables yet.
const pep::ISADescription *description_of(PepISA3CPU::ISA isa) {
  switch (isa) {
  case PepISA3CPU::ISA::Pep9: return &pep::pep9::description;
  case PepISA3CPU::ISA::Pep10: return &pep::pep10::description;
  case PepISA3CPU::ISA::Pep8: return nullptr;
  }
  return nullptr;
}

Device *create_pepisacpu(const nlohmann::json &self, System *sys, Device *par) {
  PepISA3CPU::Configuration cfg;
  try {
    parse_standard_fields(self, cfg);
    if (cfg.basename.empty()) throw ParsingError("PepISA3CPU must have a basename");
    if (!self.contains("target") || self["target"].is_null()) throw ParsingError("PepISA3CPU must have a target");
    cfg.target = self["target"].get<std::string>();
    if (!self.contains("clock") || self["clock"].is_null()) throw ParsingError("PepISA3CPU must have a clock");
    cfg.clock = self["clock"].get<std::string>();
    if (self.contains("isa") && !self["isa"].is_null()) {
      auto isa_str = self["isa"].get<std::string>();
      auto isa_opt = string_to_isa(isa_str);
      if (!isa_opt) throw ParsingError("PepISA3CPU: unknown ISA " + isa_str);
      cfg.isa = *isa_opt;
    }
  } catch (const nlohmann::json::type_error &e) {
    throw ParsingError("Failed to parse PepISA3CPU: " + std::string(e.what()));
  }
  return sys->make_device<PepISA3CPU>(par, cfg, sys);
}

void prefill_pepisacpu(nlohmann::json &obj) {
  obj["compatible"] = PepISA3CPU::compatible;
  obj["basename"];
  obj["target"];
  obj["clock"];
  obj["isa"] = isa_to_string(PepISA3CPU::ISA::Pep10);
}

void serialize_pepisacpu(nlohmann::json &obj, const System *sys, const Device *self) {
  auto casted = dynamic_cast<const PepISA3CPU *>(self);
  if (!casted) throw std::logic_error("serialize_pepisacpu called on non-PepISA3CPU device");
  obj["compatible"] = PepISA3CPU::compatible;
  obj["basename"] = casted->config().basename;
  obj["target"] = casted->casted_config().target;
  obj["clock"] = casted->casted_config().clock;
  obj["isa"] = isa_to_string(casted->casted_config().isa);
}
} // namespace

PepISA3CPU::PepISA3CPU(Configuration cfg, System *sys) : _config(cfg) {
  auto make_regs = [](System *sys, Device::ID parent) {
    auto device = sys->find_by_id(parent);
    auto self = dynamic_cast<PepISA3CPU *>(device);
    PepRegisterBank::Configuration cfg;
    cfg.basename = "regs";
    cfg.skip_serialize = true;
    self->_regbank = sys->make_device<PepRegisterBank>(parent, cfg);
  };
  sys->make_deferred(DeferredDevice{.parent = _config.id, .ctor = make_regs});
  auto make_csrs = [](System *sys, Device::ID parent) {
    auto device = sys->find_by_id(parent);
    auto self = dynamic_cast<PepISA3CPU *>(device);
    PepCSRBank::Configuration cfg;
    cfg.basename = "csrs";
    cfg.skip_serialize = true;
    self->_csrs = sys->make_device<PepCSRBank>(parent, cfg);
  };
  sys->make_deferred(DeferredDevice{.parent = _config.id, .ctor = make_csrs});
  // Pep/9 and Pep/8 need a direct connection to pwrOff to implement the STOP instruction.
  // Search for an existing pwrOff device to allow multiple CPUs to co-exist. Otherwise, create one.
  if (_config.isa != ISA::Pep10) {
    auto make_pwroff = [](System *sys, Device::ID parent) {
      auto self = dynamic_cast<PepISA3CPU *>(sys->find_by_id(parent));
      const auto existing = sys->find_all("pwrOff");
      if (existing.size() > 1) throw std::logic_error("PepISA3CPU: more than one pwrOff device");
      else if (existing.size() == 1) {
        self->_pwroff = existing.front()->capability<Target>();
        if (!self->_pwroff) throw std::logic_error("PepISA3CPU: pwrOff is not a memory target");
      } else { // Create the system's first pwrOff
        StateRegister::Configuration cfg;
        cfg.basename = "pwrOff";
        cfg.compatible = StateRegister::compatible;
        cfg.skip_serialize = true;
        cfg.span = AddressSpan(0, 0);
        self->_pwroff = sys->make_device<StateRegister>(parent, cfg);
      }
    };
    sys->make_deferred(DeferredDevice{.parent = _config.id, .ctor = make_pwroff});
  }
}

void PepISA3CPU::initialize(System *sys) {
  _op_data = Operation(Operation::Type::Standard, Operation::Kind::data, id());

  auto dev = sys->find_relative(_config.target, _config.fullname);
  if (!dev) throw std::runtime_error("PepISA3CPU: could not find target device " + _config.target);
  _target = dev->capability<Target>();
  if (!_target) throw std::runtime_error("PepISA3CPU: device " + _config.target + " is not a memory target");
  auto clk_dev = sys->find_relative(_config.clock, _config.fullname);
  if (!clk_dev) throw std::runtime_error("PepISA3CPU: could not find clock device " + _config.clock);
  auto *clk = clk_dev->capability<ClockSource>();
  if (!clk) throw std::runtime_error("PepISA3CPU: device " + _config.clock + " is not a clock source");
  set_clock_source(clk);
  _isa = description_of(_config.isa);
  if (!_isa) throw std::logic_error("PepISA3CPU: ISA " + isa_to_string(_config.isa) + " not implemented");
  _opcodes = *_isa->opcodes;
  _vectors = _isa->vectors(_burn);

  auto scan = sys->register_scan();
  using SR = RegisterScan::Register;
  static const auto RO = RegisterScan::Register::Access::Read;
  _regbank->set_initiator(id());
  _csrs->set_initiator(id());
  const auto cpuid = id();
  // Expose call depth, which is useful for implementing step modes.
  // host_access defaults to ReadWrite, which is used by the trace buffer for step_back.
  _ref_call_depth = scan->expose(SR{.byte_width = 2,
                                    .guest_access = RO,
                                    .restore_on_step_back = true,
                                    .kind = SR::Kind::Gauge,
                                    .visibility = SR::Visibility::Internal,
                                    .target = cpuid,
                                    .order = bits::hostOrder(),
                                    .name = "call_depth",
                                    .loc = &_count.call_depth});
  // Width must match the storage it points at: the pointer visitors compare sizeof(T) against byte_width.
  scan->expose(SR{.byte_width = sizeof(_count.instructions),
                  .guest_access = RO,
                  .restore_on_step_back = false,
                  .kind = SR::Kind::Count,
                  .visibility = SR::Visibility::Internal,
                  .target = cpuid,
                  .order = bits::hostOrder(),
                  .name = "icount",
                  .loc = &_count.instructions});
}

void PepISA3CPU::reset() {
  _pc = 0;
  _count = {};
}

const Device::Configuration &PepISA3CPU::config() const { return _config; }

const PepISA3CPU::Configuration &PepISA3CPU::casted_config() const { return _config; }

const Device::ID PepISA3CPU::id() const { return _config.id; }

Target *PepISA3CPU::port(MemoryKind kind) {
  // Memory is currently unified, and no microcode eeprom exists.
  switch (kind) {
  case MemoryKind::Instruction: [[fallthrough]];
  case MemoryKind::Data: return _target;
  case MemoryKind::MicrocodeROM: return nullptr;
  default: throw std::logic_error("PepISA3CPU: unknown memory kind");
  }
  return nullptr;
}

Device::Type PepISA3CPU::type() const {
  using namespace bits;
  using T = Device::Type;
  return T::ClockSink | T::Traceable | T::MemoryInitiator | T::Loadable;
}

std::unique_ptr<DeviceSerializer> PepISA3CPU::serializer() const { return make_serializer(); }

std::unique_ptr<DeviceSerializer> PepISA3CPU::make_serializer() {
  DeviceSerializer s{.parser = create_pepisacpu,
                     .prefill = prefill_pepisacpu,
                     .serialize = serialize_pepisacpu,
                     .compatible = PepISA3CPU::compatible};
  return std::make_unique<DeviceSerializer>(std::move(s));
}

void PepISA3CPU::clock_tick(PulseIndex idx, u64 tick) {
  // Create a single record for the entire instruction
  trace::Recorder::Instruction record(_trace, _may_trace);
  // TODO: when function signature changes, use that tick offset instead of this placeholder.
  record.tick(1);

  // Take PC out of the register bank for the duration of this instruction. Everything below moves it through _pc,
  // and the single store after handle() is the only version the trace ever sees. See read_pc().
  _pc = read_register_uncached(pep::Register::PC);
  const auto init_pc = _pc;
  // TODO: Should probably be an instruction access?
  u8 is = _target->read<u8, false>(_pc, op_data()).second;
  _pc += 1;
  write_register(pep::Register::IS, is);
  // Defer PC writeback until end of instruction to avoid ~3 updates on a BR (1 for to fetch IS, 1 to fetch OS, 1 for
  // the branch).
  handle(_opcodes[is]);
  // Change in PC is range [1, 3] which is the normal increment amount and probably not from a branch.
  // Since all instructions other than branches have a fixed PC increment, we can use a specialized increment encoding
  // to save ~2B/instruction in the trace. We do not use the normal encoding for calls/branches, as those can have
  // data-dependence for the branch target.
  const auto pc_delta = _pc - init_pc;
  if ((pc_delta & 0b11) == pc_delta) {
    auto r = _regbank->ref(pep::Register::PC);
    if (_may_trace) _trace.emit_incr_register(op_data(), r, static_cast<i16>(pc_delta));
    _regbank->write_pc_untraced(_pc);
  } else write_register_uncached(pep::Register::PC, _pc);
  // TODO: handle breakpoints, debug info, etc
  if (has_bps && _bp_filter.maybe_contains(_pc)) {
    // Placeholder action to ensure that the bp check is not optimized out.
    _filter_hits += 1;
  }
  record.commit();
  _count.instructions += 1;
}

void PepISA3CPU::set_clock_source(const ClockSource *src) { _clk = src; }

const ClockSource *PepISA3CPU::clock_source() const { return _clk; }

void PepISA3CPU::set_recorder(const trace::Recorder &recorder) { _trace = recorder; }

bool PepISA3CPU::can_generate_traces() const { return true; }

bool PepISA3CPU::traced() const { return _may_trace; }

void PepISA3CPU::on_traced_changed(bool enabled) { _may_trace = enabled; }

void PepISA3CPU::trace(bool enabled) {
  // The CPU is not itself a Target and it holds no state to record, so delegate to the child devices.
  _trace.set_traced(enabled);
  if (_regbank) _regbank->trace(enabled);
  if (_csrs) _csrs->trace(enabled);
}

pepp::bts::ElfMachineType PepISA3CPU::core_type() const noexcept {
  using enum pepp::bts::ElfMachineType;
  switch (_config.isa) {
  case ISA::Pep8: return EM_PEP8;
  case ISA::Pep9: return EM_PEP9;
  case ISA::Pep10: return EM_PEP10;
  }
  return EM_PEP10;
}

pepp::bts::ElfBits PepISA3CPU::core_bits() const noexcept {
  // While this is actually a 16-bit processor, we use 32-bit object code files.
  // I don't want to be responsible for defining what a 16-bit ELF is.
  return pepp::bts::ElfBits::b32;
}

pepp::bts::ElfEndian PepISA3CPU::core_endian() const noexcept { return pepp::bts::ElfEndian::be; }

std::string PepISA3CPU::stringize_next_instruction() const {
  if (_isa == nullptr || _target == nullptr) return {};
  using B = pep::SharedOpBehavior;
  // Access with debugger permissions to avoid mmio side effects.
  static const Operation peek(Operation::Type::BufferInternal, Operation::Kind::instruction);

  const u16 pc = _regbank->read_pc();
  const u8 is = _target->read<u8, false>(pc, peek).second;
  // Very slow linear-scan over instruction set. Since stringiz-ing is already slow, we are ignoring the consequences
  const auto *row = pep::row_of(_isa->instructions, is);
  const auto &op = _opcodes[is];
  if (!row || op.opcode == B::INVALID || op.opcode == B::UNIMPL)
    return fmt::format("{:04X}  {:02X}      <illegal>", pc, is);

  if (row->low_bits == pep::LowBitSpecifiers::None) return fmt::format("{:04X}  {:02X}      {}", pc, is, row->mnemonic);
  const u16 os = _target->read<u16, bits::host_is_le>(static_cast<u16>(pc + 1), peek).second;
  // Convert the low-order bits to an addressing mode string.
  const auto mode = pep::low_bit_mode(row->low_bits, static_cast<u8>(is - row->base));
  const auto &dialect = _config.isa == ISA::Pep9 ? pep::pep9::dialect() : pep::pep10::dialect();
  return fmt::format("{:04X}  {:02X}{:04X}  {:<6} 0x{:04X},{}", pc, is, os, row->mnemonic, os, dialect.name(mode));
}

void PepISA3CPU::register_core_init(Loader &loader) {
  auto mem = dynamic_cast<Device *>(_target);
  if (!mem) throw std::logic_error("PepISA3CPU: target must be a device");
  auto sp = _regbank->ref(pep::Register::SP);
  auto pc = _regbank->ref(pep::Register::PC);
  loader.copy_word(sp, mem->id(), _vectors.boot_sp, bits::Order::BigEndian);
  if (_vectors.boot_pc) loader.copy_word(pc, mem->id(), *_vectors.boot_pc, bits::Order::BigEndian);
  else loader.set_register(pc, 0);
}

void PepISA3CPU::set_burn(u16 address) {
  _burn = address;
  if (_isa) _vectors = _isa->vectors(_burn);
}

void PepISA3CPU::increment_call_depth() {
  _count.call_depth += 1;
  // Ordering does not matter here the way it does for a write since the prior is constant.
  if (_may_trace) _trace.emit_incr_register(op_data(), _ref_call_depth, 1);
}

void PepISA3CPU::decrement_call_depth() {
  _count.call_depth -= 1;
  if (_may_trace) _trace.emit_incr_register(op_data(), _ref_call_depth, -1);
}

u8 PepISA3CPU::read_packed_csr() const { return _csrs->read_packed(); }

void PepISA3CPU::write_packed_csr(u8 value) { _csrs->write_packed(value); }

void PepISA3CPU::handle(Op opcode) {
  using BC = BranchCondition;
  using enum pep::SharedOpBehavior;
  const auto operand_addr = [&] { return decode_op_addr(this, opcode.addr_mode); };
  const auto operand_value_word = [&] { return decode_op_value_word(this, opcode.addr_mode); };
  const auto operand_value_byte = [&] { return decode_op_value_byte(this, opcode.addr_mode); };
  // One switch over the whole behavior enum rather than two, which is significantly faster than a monadic/dyadic split.
  // However, we can't preload operand anymore, so we need a small lambda to defer reading it until we've figured out if
  // the insruction is dyadic or not.
  switch (opcode.opcode) {
  case UNIMPL: return unimpl_handler(this);
  case STOP: return handle_stop(this);
  case RET: return handle_ret(this);
  case SRET: return handle_sret(this);
  case RETTR: return handle_rettr(this);
  case MOVFLGA: return handle_movflga(this);
  case MOVAFLG: return handle_movaflg(this);
  case MOVSPA: return handle_movspa(this);
  case MOVASP: return handle_movasp(this);
  case HW_NOP: return handle_nop(this);
  case NEG: return handle_negr(this, opcode.target);
  case ASL: return handle_aslr(this, opcode.target);
  case ASR: return handle_asrr(this, opcode.target);
  case NOT: return handle_notr(this, opcode.target);
  case ROL: return handle_rolr(this, opcode.target);
  case ROR: return handle_rorr(this, opcode.target);
  case SCALL: return handle_scall(this);
  // A non-unary first reads OS. PC then points to first byte of subsequent instruction.
  case NONUNARY_TRAP: operand_value_word(); [[fallthrough]];
  case UNARY_TRAP: return handle_trap(this);
  case BR: return handle_unconditional_branch(this, opcode, operand_value_word());
  case BRLE: return handle_branch(this, opcode, BC::LE, operand_value_word());
  case BRLT: return handle_branch(this, opcode, BC::LT, operand_value_word());
  case BREQ: return handle_branch(this, opcode, BC::EQ, operand_value_word());
  case BRNE: return handle_branch(this, opcode, BC::NE, operand_value_word());
  case BRGE: return handle_branch(this, opcode, BC::GE, operand_value_word());
  case BRGT: return handle_branch(this, opcode, BC::GT, operand_value_word());
  case BRV: return handle_branch(this, opcode, BC::V, operand_value_word());
  case BRC: return handle_branch(this, opcode, BC::C, operand_value_word());
  case CALL: return handle_call(this, opcode, operand_value_word());
  case ADDSP: return handle_addsp(this, opcode, operand_value_word());
  case SUBSP: return handle_subsp(this, opcode, operand_value_word());
  case ADD: return handle_addr(this, opcode, operand_value_word());
  case SUB: return handle_subr<false>(this, opcode, operand_value_word());
  case SUB_PEP9: return handle_subr<true>(this, opcode, operand_value_word());
  case AND: return handle_bitopr(this, opcode, Bitop::AND, operand_value_word());
  case OR: return handle_bitopr(this, opcode, Bitop::OR, operand_value_word());
  case XOR: return handle_bitopr(this, opcode, Bitop::XOR, operand_value_word());
  case CPW: return handle_cpwr<false>(this, opcode, operand_value_word());
  case CPW_PEP9: return handle_cpwr<true>(this, opcode, operand_value_word());
  case CPB: return handle_cpbr(this, opcode, operand_value_byte());
  case LDW: return handle_ldwr(this, opcode, operand_value_word());
  case LDB: return handle_ldbr<false>(this, opcode, operand_value_byte());
  case LDB_PEP9: return handle_ldbr<true>(this, opcode, operand_value_byte());
  case STW: return handle_stwr(this, opcode, operand_addr());
  case STB: return handle_stbr(this, opcode, operand_addr());
  default: throw std::logic_error("Unknown opcode behavior");
  }
}