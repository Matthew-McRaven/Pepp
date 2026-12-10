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
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include "core/arch/pepx/pep_arch.hpp"
#include "core/sim/api/clock.hpp"
#include "core/sim/api/device.hpp"
#include "core/sim/api/memory.hpp"

class System;

// The configuration shared by every Pep CPU.
struct PepCPUConfiguration : public Device::Configuration {
  pep::ISA isa = pep::ISA::Pep10;
  // Name of device to use as the target for memory access. Resolved to Target* during initialize().
  std::string target;
  // Name of the clock driving this CPU. Resolved to ClockSource* during initialize().
  std::string clock;
};

// The cpu argument prefixes error messages (e.g., "PepISA3CPU").
// Throws ParsingError if a required field is missing or the ISA is unknown.
void parse_pep_cpu_fields(const nlohmann::json &self, PepCPUConfiguration &cfg, std::string_view cpu);
void prefill_pep_cpu_fields(nlohmann::json &obj, std::string_view compatible);
void serialize_pep_cpu_fields(nlohmann::json &obj, const PepCPUConfiguration &cfg, std::string_view compatible);

// Throw std::runtime_error if the device is missing or lacks the capability.
Target *resolve_target(System *sys, const PepCPUConfiguration &cfg, std::string_view cpu);
ClockSource *resolve_clock(System *sys, const PepCPUConfiguration &cfg, std::string_view cpu);
// Returns the system's only pwrOff. Writing it halts the CPU, so that the clock watching it stops.
Target *find_pwroff(System *sys, std::string_view cpu);
