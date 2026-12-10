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
#include "core/langs/ucode/pep_str.hpp"
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <variant>
#include <vector>

std::string pep::ucode::format(const uarch::ControlWord &controls) {
  std::vector<std::string> values, clocks;
  for (const auto &def : uarch::signal_definitions) {
    if (!controls.is_enabled(def.signal)) continue;
    else if (def.kind == uarch::SignalKind::Clock) clocks.emplace_back(def.name);
    else if (def.kind == uarch::SignalKind::Flag) values.emplace_back(def.name);
    else values.emplace_back(fmt::format("{}={}", def.name, controls.get(def.signal)));
  }
  if (clocks.empty()) return fmt::format("{}", fmt::join(values, ", "));
  else if (values.empty()) return fmt::format("{}", fmt::join(clocks, ", "));
  return fmt::format("{}; {}", fmt::join(values, ", "), fmt::join(clocks, ", "));
}

std::string pep::ucode::format(const Test &test, const uarch::Description &desc) {
  if (const auto mem = std::get_if<MemoryTest>(&test))
    return fmt::format("Mem[0x{:04X}]=0x{:0{}X}", mem->address, mem->value, 2 * mem->size);
  else if (const auto reg = std::get_if<RegisterTest>(&test))
    return fmt::format("{}=0x{:0{}X}", uarch::name_of(reg->reg), reg->value, 2 * uarch::byte_width(reg->reg));
  const auto &status = std::get<StatusTest>(test);
  return fmt::format("{}={}", desc.status_bits[status.bit], status.value ? 1 : 0);
}

std::string pep::ucode::format(const Line &line, const uarch::Description &desc) {
  const auto comment = line.comment.value_or("");
  if (line.type == Line::Type::Code) return format(line.controls) + comment;
  std::vector<std::string> tests;
  for (const auto &test : line.tests) tests.emplace_back(format(test, desc));
  const auto unit = line.type == Line::Type::Pre ? "UnitPre" : "UnitPost";
  if (tests.empty()) return fmt::format("{}:{}", unit, comment);
  return fmt::format("{}: {}{}", unit, fmt::join(tests, ", "), comment);
}

std::string pep::ucode::format(const Program &program, const uarch::Description &desc, FormatStyle style) {
  std::string ret;
  for (const auto &line : program.lines) {
    if (style == FormatStyle::Listing && line.address) ret += fmt::format("{}. ", *line.address + 1);
    ret += format(line, desc) + "\n";
  }
  return ret;
}
