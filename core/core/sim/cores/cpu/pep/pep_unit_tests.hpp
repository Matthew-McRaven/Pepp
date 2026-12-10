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
#include <span>
#include <variant>
#include <vector>
#include "core/ds/alloc/pagechain.hpp"
#include "core/langs/ucode/pep_ir.hpp"
#include "core/math/bitmanip/order.hpp"
#include "core/sim/api/device.hpp"
#include "core/sim/debugger/register_scanner.hpp"
#include "core/sim/debugger/tvm_apply_backend.hpp"
#include "core/sim/debugger/tvm_interpreter.hpp"

class PepMicroCPU;
class System;

// The bytes at offset in a memory target.
struct MemoryLocation {
  Device::ID device{};
  u32 offset = 0;
};

// A value held by a register (or field) of the RegisterScan or by memory. ISA-independent.
struct Condition {
  std::variant<RegisterScan::RegisterRef, MemoryLocation> location;
  u64 value = 0;
  // In bytes. A field's width is that of its register.
  u8 width = 0;
  // Order of value's bytes at the location.
  bits::Order order = bits::Order::LittleEndian;
};

// A UnitPre/UnitPost that failed.
// A precondition fails if its write is refused (e.g., to M1).
struct ConditionFailure {
  // 0-based source line.
  u32 line = 0;
  // 0-based position among the line's tests.
  u32 test = 0;
  bool operator==(const ConditionFailure &) const = default;
};

// The UnitPre and UnitPost lines of a microcode program.
// Preconditions write through the RegisterScan and the CPU's memory target, and postconditions compare against them.
class PepUnitTests {
public:
  // Must be constructed after the system initializes, since compiling looks up the CPU's registers.
  PepUnitTests(System &sys, const PepMicroCPU &cpu);
  ~PepUnitTests();
  PepUnitTests(const PepUnitTests &) = delete;
  PepUnitTests &operator=(const PepUnitTests &) = delete;

  // Replace exisiting pre/post conditions
  void compile(const pep::ucode::Program &program);
  std::vector<ConditionFailure> run_preconditions();
  std::vector<ConditionFailure> run_postconditions();

private:
  struct Compiled {
    u32 line = 0;                       // Source line number, 0-based
    pepp::bts::Buffer::Location code{}; // Pointer to the compiled TVM program.
  };
  // Throws if the CPU exposes no register named by a test.
  std::vector<Condition> resolve(const pep::ucode::Line &line) const;
  pepp::bts::Buffer::Location compile_line(const pep::ucode::Line &line);
  std::vector<ConditionFailure> run(std::span<const Compiled> programs);
  void free_programs();

  std::shared_ptr<pepp::bts::BufferManager> _mgr;
  RegisterScan *_scan = nullptr;
  const pep::uarch::Description *_desc = nullptr;
  Device::ID _cpu{}, _memory{};
  // Owned by _interp.
  tvm::AssertBackend *_asserts = nullptr;
  std::unique_ptr<tvm::Interpreter> _interp;
  std::vector<Compiled> _pre, _post;
};
