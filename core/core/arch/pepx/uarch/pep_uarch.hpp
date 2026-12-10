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
#include <array>
#include <bitset>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include "core/arch/pepx/pep_arch.hpp"
#include "core/integers.h"

namespace pep::uarch {
// All data-path control signals, sorted in printing order.
// Union of all architectures and bus widths.
enum class Signal : u8 {
  MemRead,
  MemWrite,
  A,
  B,
  EOMux,
  MARMux,
  AMux,
  ALU,
  CSMux,
  AndZ,
  CMux,
  C,
  MDRMux,
  MDROMux,
  MDREMux,
  NCk,
  ZCk,
  VCk,
  CCk,
  SCk,
  MARCk,
  LoadCk,
  MDRCk,
  MDROCk,
  MDRECk,
  // Must be last, by convention!
  MAX_VALUE
};
inline constexpr std::size_t signal_count = std::to_underlying(Signal::MAX_VALUE);

// Syntactic category of a signal.
enum class SignalKind : u8 {
  // Appears bare after the semicolon (e.g., LoadCk).
  Clock,
  // Appears bare before the semicolon (e.g., MemRead).
  Flag,
  // Appears as name=value before the semicolon (e.g., ALU=1).
  Value,
};

struct SignalDefinition {
  std::string_view name;
  Signal signal = Signal::MAX_VALUE;
  SignalKind kind = SignalKind::Value;
  u8 bit_width = 1;
};

// The signals asserted in one cycle. Missing signals are 0.
struct ControlWord {
  std::array<u8, signal_count> values{};
  std::bitset<signal_count> enabled{};

  constexpr u8 get(Signal s) const { return values[std::to_underlying(s)]; }
  constexpr bool is_enabled(Signal s) const { return enabled.test(std::to_underlying(s)); }
  constexpr void set(Signal s, u8 value) {
    values[std::to_underlying(s)] = value;
    enabled.set(std::to_underlying(s));
  }
  constexpr void clear(Signal s) {
    values[std::to_underlying(s)] = 0;
    enabled.reset(std::to_underlying(s));
  }
  constexpr bool operator==(const ControlWord &) const = default;
};

// A contiguous, named range of 1-byte registers within the datapath.
struct BankRegister {
  std::string_view name;
  u8 offset = 0;
  u8 byte_width = 1;
  // If a read-only register, its big-endian value. Empty for RW regs.
  std::optional<u32> constant = std::nullopt;
};

struct Description {
  std::span<const SignalDefinition> controls;
  // Architecturally-visible regs, directly accesible via A/B/C
  std::span<const BankRegister> registers;
  // Microarchitecture-only regs, not directly accessible via A/B/C
  std::span<const BankRegister> hidden;
  // Collection of single-bit control/status regs.
  std::span<const std::string_view> status_bits;
  u8 data_bus_bytes = 1;
  // MemRead or MemWrite must stay asserted for this many cycles to transfer data.
  u8 memory_cycles = 3;
};

// Return nullptr or nullopt if no row matches. Names match case-insensitively.
const SignalDefinition *find_signal(const Description &desc, std::string_view name);
const SignalDefinition *find_signal(const Description &desc, Signal signal);
const BankRegister *find_register(std::span<const BankRegister> registers, std::string_view name);
std::optional<u8> find_status_bit(const Description &desc, std::string_view name);
// Returns nullptr if the ISA has no datapath or data_bus_bytes is not 1 or 2.
const Description *datapath_of(ISA isa, u8 data_bus_bytes);
// Returns the bytes spanned by a bank of registers.
u8 bank_bytes(std::span<const BankRegister> registers);
// Returns the offset of the first constant register, which LoadCk must not overwrite. If none is constant, returns
// bank_bytes(registers).
u8 first_constant_offset(std::span<const BankRegister> registers);

enum class AluFunction : u8 {
  A = 0,
  APlusB,
  APlusBPlusCin,
  APlusNotBPlus1,
  APlusNotBPlusCin,
  AAndB,
  ANandB,
  AOrB,
  ANorB,
  AXorB,
  NotA,
  AslA,
  RolA,
  AsrA,
  RorA,
  // Output 0 from ALU and extract low nibble of A as NZVC.
  Zero,
};

// Indexed by Signal.
inline constexpr auto signal_definitions = std::to_array<SignalDefinition>({
    {"MemRead", Signal::MemRead, SignalKind::Flag},
    {"MemWrite", Signal::MemWrite, SignalKind::Flag},
    {"A", Signal::A, SignalKind::Value, 5},
    {"B", Signal::B, SignalKind::Value, 5},
    {"EOMux", Signal::EOMux},
    {"MARMux", Signal::MARMux},
    {"AMux", Signal::AMux},
    {"ALU", Signal::ALU, SignalKind::Value, 4},
    {"CSMux", Signal::CSMux},
    {"AndZ", Signal::AndZ},
    {"CMux", Signal::CMux},
    {"C", Signal::C, SignalKind::Value, 5},
    {"MDRMux", Signal::MDRMux},
    {"MDROMux", Signal::MDROMux},
    {"MDREMux", Signal::MDREMux},
    {"NCk", Signal::NCk, SignalKind::Clock},
    {"ZCk", Signal::ZCk, SignalKind::Clock},
    {"VCk", Signal::VCk, SignalKind::Clock},
    {"CCk", Signal::CCk, SignalKind::Clock},
    {"SCk", Signal::SCk, SignalKind::Clock},
    {"MARCk", Signal::MARCk, SignalKind::Clock},
    {"LoadCk", Signal::LoadCk, SignalKind::Clock},
    {"MDRCk", Signal::MDRCk, SignalKind::Clock},
    {"MDROCk", Signal::MDROCk, SignalKind::Clock},
    {"MDRECk", Signal::MDRECk, SignalKind::Clock},
});

// Ensure signal_definitions remains in-order compared to Signal.
static_assert([] {
  for (std::size_t index = 0; index < signal_definitions.size(); index++)
    if (std::to_underlying(signal_definitions[index].signal) != index) return false;
  return signal_definitions.size() == signal_count;
}());

// Create the valid set of signals for a given microarchitecture.
template <std::size_t N> constexpr std::array<SignalDefinition, N> select_signals(std::array<Signal, N> selected) {
  std::array<SignalDefinition, N> ret{};
  for (std::size_t index = 0; index < N; index++) ret[index] = signal_definitions[std::to_underlying(selected[index])];
  return ret;
}

inline constexpr auto one_byte_signals = select_signals(std::to_array<Signal>({
    Signal::MemRead, Signal::MemWrite, Signal::A,     Signal::B,     Signal::AMux,  Signal::ALU,    Signal::CSMux,
    Signal::AndZ,    Signal::CMux,     Signal::C,     Signal::MDRMux, Signal::NCk,  Signal::ZCk,    Signal::VCk,
    Signal::CCk,     Signal::SCk,      Signal::MARCk, Signal::LoadCk, Signal::MDRCk,
}));

inline constexpr auto two_byte_signals = select_signals(std::to_array<Signal>({
    Signal::MemRead, Signal::MemWrite, Signal::A,      Signal::B,      Signal::EOMux,  Signal::MARMux,
    Signal::AMux,    Signal::ALU,      Signal::CSMux,  Signal::AndZ,   Signal::CMux,   Signal::C,
    Signal::MDROMux, Signal::MDREMux,  Signal::NCk,    Signal::ZCk,    Signal::VCk,    Signal::CCk,
    Signal::SCk,     Signal::MARCk,    Signal::LoadCk, Signal::MDROCk, Signal::MDRECk,
}));

// Shared registers across all versions of Pep. Only the value of one constant register (m4) varies between arches.
constexpr std::array<BankRegister, 16> make_bank_registers(u16 m4) {
  return {{
      {"A", 0, 2},
      {"X", 2, 2},
      {"SP", 4, 2},
      {"PC", 6, 2},
      {"IR", 8, 3},
      {"T1", 11, 1},
      {"T2", 12, 2},
      {"T3", 14, 2},
      {"T4", 16, 2},
      {"T5", 18, 2},
      {"T6", 20, 2},
      {"M1", 22, 2, 0x0001},
      {"M2", 24, 2, 0x0203},
      {"M3", 26, 2, 0x0408},
      {"M4", 28, 2, m4},
      {"M5", 30, 2, 0xFEFF},
  }};
}

// Byte offsets in the hidden bank. MDR and MDRE share offset 2, since they are mutually exclusive.
// MicroPC is two bytes, big-endian.
enum class Hidden : u8 { MARA = 0, MARB = 1, MDR = 2, MDRE = 2, MDRO = 3, MicroPC = 4, MemoryCycle = 6 };

inline constexpr auto one_byte_hidden = std::to_array<BankRegister>({
    {"MARA", std::to_underlying(Hidden::MARA)},
    {"MARB", std::to_underlying(Hidden::MARB)},
    {"MDR", std::to_underlying(Hidden::MDR)},
});

inline constexpr auto two_byte_hidden = std::to_array<BankRegister>({
    {"MARA", std::to_underlying(Hidden::MARA)},
    {"MARB", std::to_underlying(Hidden::MARB)},
    {"MDRE", std::to_underlying(Hidden::MDRE)},
    {"MDRO", std::to_underlying(Hidden::MDRO)},
});

// Bit positions with the status byte with the low nibble retaining ISA CPU's NZVC layout.
enum class StatusPosition : u8 {
  C = 0,
  V = 1,
  Z = 2,
  N = 3,
  // Shadow carry.
  S = 4,
};
constexpr u8 csr_mask(StatusPosition bit) { return static_cast<u8>(1 << std::to_underlying(bit)); }
inline constexpr u8 nzvc_mask = 0x0F;

inline constexpr auto status_bits_with_s = std::to_array<std::string_view>({"N", "Z", "V", "C", "S"});

// Select the signals and hidden registers for a bus of data_bus_bytes bytes.
constexpr Description make_datapath(std::span<const BankRegister> registers, u8 data_bus_bytes) {
  const bool one_byte = data_bus_bytes == 1;
  return {.controls = one_byte ? std::span<const SignalDefinition>(one_byte_signals) : two_byte_signals,
          .registers = registers,
          .hidden = one_byte ? std::span<const BankRegister>(one_byte_hidden) : two_byte_hidden,
          .status_bits = status_bits_with_s,
          .data_bus_bytes = data_bus_bytes};
}
} // namespace pep::uarch
