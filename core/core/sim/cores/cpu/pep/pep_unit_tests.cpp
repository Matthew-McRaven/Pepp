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
#include "core/sim/cores/cpu/pep/pep_unit_tests.hpp"
#include <array>
#include <stdexcept>
#include <string>
#include <variant>
#include "core/math/bitmanip/copy.hpp"
#include "core/sim/cores/cpu/pep/pep_uarch.hpp"
#include "core/sim/debugger/register_scanner.hpp"
#include "core/sim/debugger/tvm_encoding.hpp"
#include "core/sim/system.hpp"

namespace {
using namespace tvm::EncodedOp;
using CC = tvm::ConditionCode;

// Writes made on the user's behalf, which must not raise events (e.g., a write to pwrOff).
const Operation debugger_write{Operation::Type::Application, Operation::Kind::data};
// G holds when N and Z are clear, so a CCB on this fails only when F reports a refused access.
constexpr auto accessed = static_cast<CC>(static_cast<u16>(CC::E) | static_cast<u16>(CC::G) | static_cast<u16>(CC::L));

template <typename Encoded> void emit_op(pepp::bts::Buffer &code, const Encoded &encoded) {
  code.append({encoded.data(), encoded.size()});
}

// Select register or memory mode for the ops that follow. LMR keeps L, so only TR matters.
void emit_mode(pepp::bts::Buffer &code, bool registers) {
  tvm::Flags flags{};
  flags.TR = registers;
  emit_op(code, LDR<tvm::RegMask::FLAGS>{flags.as_u8()}.encode());
}

template <std::size_t N> std::array<u8, N> to_bytes(u64 value, bits::Order order) {
  std::array<u8, N> ret{};
  bits::memcpy_endian(bits::span<u8>{ret.data(), N}, order, value);
  return ret;
}

// Append an immediate op whose payload is width bytes of value. Tests are at most 3 bytes wide (e.g., IR).
template <typename Encoder>
void emit_immediate(pepp::bts::Buffer &code, const Encoder &encoder, u64 value, u8 width, bits::Order order) {
  switch (width) {
  case 1: return emit_op(code, encoder.encode(to_bytes<1>(value, order)));
  case 2: return emit_op(code, encoder.encode(to_bytes<2>(value, order)));
  case 3: return emit_op(code, encoder.encode(to_bytes<3>(value, order)));
  default: throw std::logic_error("PepUnitTests: unsupported test width " + std::to_string(width));
  }
}

tvm::SegmentPair split(u32 value) { return {.hi = static_cast<u16>(value >> 16), .lo = static_cast<u16>(value)}; }

void emit_set(pepp::bts::Buffer &code, const Condition &condition) {
  const auto access = debugger_write.as_u16();
  if (const auto *ref = std::get_if<RegisterScan::RegisterRef>(&condition.location)) {
    emit_mode(code, true);
    const SetRegI<false> set{.access = access, .reg = ref->reg.value, .field = ref->field.value};
    emit_immediate(code, set, condition.value, condition.width, condition.order);
  } else {
    const auto &mem = std::get<MemoryLocation>(condition.location);
    emit_mode(code, false);
    const SetMemI<false> set{.access = access, .dev = mem.device.value, .off = split(mem.offset)};
    emit_immediate(code, set, condition.value, condition.width, condition.order);
  }
}

void emit_compare(pepp::bts::Buffer &code, const Condition &condition) {
  if (const auto *ref = std::get_if<RegisterScan::RegisterRef>(&condition.location)) {
    emit_mode(code, true);
    emit_immediate(code, CmpRegI(ref->reg.value, ref->field.value), condition.value, condition.width, condition.order);
  } else {
    const auto &mem = std::get<MemoryLocation>(condition.location);
    emit_mode(code, false);
    CmpMemI cmp{};
    cmp.dev = mem.device.value, cmp.off = split(mem.offset);
    emit_immediate(code, cmp, condition.value, condition.width, condition.order);
  }
}

// Follow each condition's op with a CCB, so that the condition's index reports a failure unless holds is met.
template <typename PutOp>
void compile_conditions(pepp::bts::Buffer &code, std::span<const Condition> conditions, CC holds, PutOp emitter) {
  for (u32 index = 0; index < conditions.size(); index++) {
    emitter(code, conditions[index]);
    emit_op(code, CCB{holds, index}.encode());
  }
  emit_op(code, Halt<0>{}.encode());
}

// Write each condition, failing those whose write is refused.
void compile_pre(pepp::bts::Buffer &code, std::span<const Condition> conditions) {
  compile_conditions(code, conditions, accessed, emit_set);
}

// Compare each condition, failing those that differ or cannot be read.
void compile_post(pepp::bts::Buffer &code, std::span<const Condition> conditions) {
  compile_conditions(code, conditions, CC::E, emit_compare);
}
} // namespace

PepUnitTests::PepUnitTests(System &sys, const PepMicroCPU &cpu)
    : _mgr(sys.buffer_manager()), _scan(sys.register_scan()), _desc(&cpu.description()), _cpu(cpu.id()) {
  const auto &cfg = cpu.casted_config();
  auto *memory = sys.find_relative(cfg.target, cfg.fullname);
  if (!memory) throw std::logic_error("PepUnitTests: could not find target device " + cfg.target);
  _memory = memory->id();
  auto backend = std::make_unique<tvm::AssertBackend>(_mgr, &sys);
  _asserts = backend.get();
  _interp = std::make_unique<tvm::Interpreter>(_mgr, std::move(backend));
}

PepUnitTests::~PepUnitTests() { free_programs(); }

void PepUnitTests::compile(const pep::ucode::Program &program) {
  using Type = pep::ucode::Line::Type;
  free_programs();
  for (u32 index = 0; index < program.lines.size(); index++) {
    const auto &line = program.lines[index];
    if (line.type == Type::Pre) _pre.push_back({index, compile_line(line)});
    else if (line.type == Type::Post) _post.push_back({index, compile_line(line)});
  }
}

std::vector<ConditionFailure> PepUnitTests::run_preconditions() { return run(_pre); }

std::vector<ConditionFailure> PepUnitTests::run_postconditions() { return run(_post); }

std::vector<Condition> PepUnitTests::resolve(const pep::ucode::Line &line) const {
  const auto find = [&](std::string_view name) {
    const auto ref = _scan->find(name, _cpu);
    if (!ref) throw std::logic_error("PepUnitTests: CPU exposes no register " + std::string(name));
    return *ref;
  };
  std::vector<Condition> ret;
  ret.reserve(line.tests.size());
  for (const auto &test : line.tests) {
    // A memory test's value is big-endian, which is the order of its bytes in memory. Registers take little-endian
    // immediates, since the RegisterScan converts them to the register's order.
    if (const auto *mem = std::get_if<pep::ucode::MemoryTest>(&test))
      ret.push_back({MemoryLocation{_memory, mem->address}, mem->value, mem->size, bits::Order::BigEndian});
    else if (const auto *reg = std::get_if<pep::ucode::RegisterTest>(&test))
      ret.push_back({find(pep::uarch::name_of(reg->reg)), reg->value, pep::uarch::byte_width(reg->reg),
                     bits::Order::LittleEndian});
    else if (const auto *status = std::get_if<pep::ucode::StatusTest>(&test))
      ret.push_back({find(_desc->status_bits[status->bit]), status->value ? 1u : 0u, 1, bits::Order::LittleEndian});
  }
  return ret;
}

pepp::bts::Buffer::Location PepUnitTests::compile_line(const pep::ucode::Line &line) {
  // Resolve before allocating, so that an unknown register leaks no buffer.
  const auto conditions = resolve(line);
  auto &code = *_mgr->alloc_buffer();
  const auto start = code.location();
  if (line.type == pep::ucode::Line::Type::Pre) compile_pre(code, conditions);
  else compile_post(code, conditions);
  return start;
}

std::vector<ConditionFailure> PepUnitTests::run(std::span<const Compiled> programs) {
  std::vector<ConditionFailure> ret;
  for (const auto &program : programs) {
    _asserts->clear_failures();
    _interp->run(program.code, tvm::RegisterRetention::None);
    if (_interp->stop_cause() != tvm::StopCause::None)
      throw std::logic_error("PepUnitTests: test program hard-stopped");
    for (const auto test : _asserts->failures()) ret.push_back({program.line, test});
  }
  return ret;
}

void PepUnitTests::free_programs() {
  for (const auto *programs : {&_pre, &_post})
    for (const auto &program : *programs) _mgr->free_buffer(program.code.id);
  _pre.clear(), _post.clear();
}
