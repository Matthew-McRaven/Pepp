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
#include "core/sim/cores/cpu/pep/pep_cpu_config.hpp"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include "core/sim/system.hpp"
#include "core/sim/systemparser.hpp"

void parse_pep_cpu_fields(const nlohmann::json &self, PepCPUConfiguration &cfg, std::string_view cpu) {
  const std::string name(cpu);
  parse_standard_fields(self, cfg);
  if (cfg.basename.empty()) throw ParsingError(name + " must have a basename");
  if (!self.contains("target") || self["target"].is_null()) throw ParsingError(name + " must have a target");
  cfg.target = self["target"].get<std::string>();
  if (!self.contains("clock") || self["clock"].is_null()) throw ParsingError(name + " must have a clock");
  cfg.clock = self["clock"].get<std::string>();
  if (self.contains("isa") && !self["isa"].is_null()) {
    const auto isa_str = self["isa"].get<std::string>();
    const auto isa = pep::isa_from_string(isa_str);
    if (!isa) throw ParsingError(name + ": unknown ISA " + isa_str);
    cfg.isa = *isa;
  }
}

void prefill_pep_cpu_fields(nlohmann::json &obj, std::string_view compatible) {
  obj["compatible"] = compatible;
  obj["basename"];
  obj["target"];
  obj["clock"];
  obj["isa"] = std::string(pep::to_string(pep::ISA::Pep10));
}

void serialize_pep_cpu_fields(nlohmann::json &obj, const PepCPUConfiguration &cfg, std::string_view compatible) {
  obj["compatible"] = compatible;
  obj["basename"] = cfg.basename;
  obj["target"] = cfg.target;
  obj["clock"] = cfg.clock;
  obj["isa"] = std::string(pep::to_string(cfg.isa));
}

Target *resolve_target(System *sys, const PepCPUConfiguration &cfg, std::string_view cpu) {
  const std::string name(cpu);
  auto *dev = sys->find_relative(cfg.target, cfg.fullname);
  if (!dev) throw std::runtime_error(name + ": could not find target device " + cfg.target);
  auto *target = dev->capability<Target>();
  if (!target) throw std::runtime_error(name + ": device " + cfg.target + " is not a memory target");
  return target;
}

ClockSource *resolve_clock(System *sys, const PepCPUConfiguration &cfg, std::string_view cpu) {
  const std::string name(cpu);
  auto *dev = sys->find_relative(cfg.clock, cfg.fullname);
  if (!dev) throw std::runtime_error(name + ": could not find clock device " + cfg.clock);
  auto *clk = dev->capability<ClockSource>();
  if (!clk) throw std::runtime_error(name + ": device " + cfg.clock + " is not a clock source");
  return clk;
}

Target *find_pwroff(System *sys, std::string_view cpu) {
  const std::string name(cpu);
  const auto existing = sys->find_all("pwrOff");
  if (existing.size() != 1) throw std::logic_error(name + ": halting needs exactly one pwrOff device");
  auto *pwroff = existing.front()->capability<Target>();
  if (!pwroff) throw std::logic_error(name + ": pwrOff is not a memory target");
  return pwroff;
}
