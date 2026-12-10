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

struct Description {
  std::span<const SignalDefinition> controls;
  // Collection of single-bit control/status regs.
  std::span<const std::string_view> status_bits;
  u8 data_bus_bytes = 1;
  // MemRead or MemWrite must stay asserted for this many cycles to transfer data.
  u8 memory_cycles = 3;
};

// Return nullptr or nullopt if no row matches. Names match case-insensitively.
const SignalDefinition *find_signal(const Description &desc, std::string_view name);
const SignalDefinition *find_signal(const Description &desc, Signal signal);
std::optional<u8> find_status_bit(const Description &desc, std::string_view name);
// Returns nullptr if the ISA has no datapath or data_bus_bytes is not 1 or 2.
const Description *datapath_of(ISA isa, u8 data_bus_bytes);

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

// Named positions within Pep/N register bank
enum class NamedRegister : u8 {
  A = 0, X = 2, SP = 4, PC = 6, IR = 8, T1 = 11, T2 = 12, T3 = 14,
  T4 = 16, T5 = 18, T6 = 20, M1 = 22, M2 = 24, M3 = 26, M4 = 28, M5 = 30,
};

// Expose registers as a flat array.
inline constexpr auto bank_registers = [] {
  using enum NamedRegister;
  return std::to_array<NamedRegister>({A, X, SP, PC, IR, T1, T2, T3, T4, T5, T6, M1, M2, M3, M4, M5});
}();

constexpr u8 byte_width(NamedRegister reg) {
  using enum NamedRegister;
  switch (reg) {
  case IR: return 3;
  case T1: return 1;
  default: return 2;
  }
}

constexpr std::string_view name_of(NamedRegister reg) {
  using enum NamedRegister;
  switch (reg) {
  case A: return "A";
  case X: return "X";
  case SP: return "SP";
  case PC: return "PC";
  case IR: return "IR";
  case T1: return "T1";
  case T2: return "T2";
  case T3: return "T3";
  case T4: return "T4";
  case T5: return "T5";
  case T6: return "T6";
  case M1: return "M1";
  case M2: return "M2";
  case M3: return "M3";
  case M4: return "M4";
  case M5: return "M5";
  }
  return "";
}

// Names match case-insensitively.
std::optional<NamedRegister> find_bank_register(std::string_view name);

inline constexpr u8 bank_bytes = std::to_underlying(NamedRegister::M5) + byte_width(NamedRegister::M5);
// M1 through M5 hold constants, which LoadCk must not overwrite.
inline constexpr u8 first_constant_offset = std::to_underlying(NamedRegister::M1);

// Returns the reset value of the bank byte at offset. Returns nullopt for bytes without one and for Pep/8.
constexpr std::optional<u8> initial_value_for(ISA isa, u8 offset) {
  if (isa == ISA::Pep8) return std::nullopt;
  using enum NamedRegister;
  constexpr auto at = [](NamedRegister reg, u8 byte = 0) { return static_cast<u8>(std::to_underlying(reg) + byte); };
  switch (offset) {
  case at(M1): return 0x00;
  case at(M1, 1): return 0x01;
  case at(M2): return 0x02;
  case at(M2, 1): return 0x03;
  case at(M3): return 0x04;
  case at(M3, 1): return 0x08;
  case at(M4): return isa == ISA::Pep9 ? 0xF7 : 0xF0;
  case at(M4, 1): return isa == ISA::Pep9 ? 0xFB : 0xF6;
  case at(M5): return 0xFE;
  case at(M5, 1): return 0xFF;
  default: return std::nullopt;
  }
}

// Byte offsets in the hidden bank. MDR and MDRE share offset 2, since they are mutually exclusive.
// MicroPC is two bytes, big-endian. CycleStatus holds the simulator's error code, where 0 means none.
enum class HiddenRegister : u8 {
  MARA = 0,
  MARB = 1,
  MDR = 2,
  MDRE = 2,
  MDRO = 3,
  MicroPC = 4,
  MemoryCycle = 6,
  CycleStatus = 7,
};

inline constexpr auto one_byte_hidden = [] {
  using enum HiddenRegister;
  return std::to_array<HiddenRegister>({MARA, MARB, MDR});
}();
inline constexpr auto two_byte_hidden = [] {
  using enum HiddenRegister;
  return std::to_array<HiddenRegister>({MARA, MARB, MDRE, MDRO});
}();

// Return hidden registers which depend on the bus width.
constexpr std::span<const HiddenRegister> hidden_registers(u8 data_bus_bytes) {
  return data_bus_bytes == 1 ? std::span<const HiddenRegister>(one_byte_hidden) : two_byte_hidden;
}

// Registers not directly writable by microcode.
inline constexpr auto hidden_state = [] {
  using enum HiddenRegister;
  return std::to_array<HiddenRegister>({MicroPC, MemoryCycle, CycleStatus});
}();
inline constexpr u8 hidden_bytes = std::to_underlying(HiddenRegister::CycleStatus) + 1;

constexpr u8 byte_width(HiddenRegister reg) { return reg == HiddenRegister::MicroPC ? 2 : 1; }

// MDR and MDRE share an offset, so the bus width selects between their names.
constexpr std::string_view name_of(HiddenRegister reg, u8 data_bus_bytes) {
  switch (reg) {
  case HiddenRegister::MARA: return "MARA";
  case HiddenRegister::MARB: return "MARB";
  case HiddenRegister::MDR: return data_bus_bytes == 1 ? "MDR" : "MDRE";
  case HiddenRegister::MDRO: return "MDRO";
  case HiddenRegister::MicroPC: return "MicroPC";
  case HiddenRegister::MemoryCycle: return "MemoryCycle";
  case HiddenRegister::CycleStatus: return "CycleStatus";
  }
  return "";
}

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

struct StatusBitDefinition {
  std::string_view name;
  StatusPosition position;
};

inline constexpr auto status_bit_definitions = std::to_array<StatusBitDefinition>({
    {"N", StatusPosition::N},
    {"Z", StatusPosition::Z},
    {"V", StatusPosition::V},
    {"C", StatusPosition::C},
    {"S", StatusPosition::S},
});

inline constexpr auto status_bits_with_s = [] {
  std::array<std::string_view, status_bit_definitions.size()> ret{};
  for (std::size_t index = 0; index < ret.size(); index++) ret[index] = status_bit_definitions[index].name;
  return ret;
}();

// Returns the datapath for a given bus size. Shared across all ISAs.
constexpr Description make_datapath(u8 data_bus_bytes) {
  const bool one_byte = data_bus_bytes == 1;
  return {.controls = one_byte ? std::span<const SignalDefinition>(one_byte_signals) : two_byte_signals,
          .status_bits = status_bits_with_s,
          .data_bus_bytes = data_bus_bytes};
}
inline constexpr Description one_byte_datapath = make_datapath(1);
inline constexpr Description two_byte_datapath = make_datapath(2);
} // namespace pep::uarch
