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
#include "core/arch/pepx/pep_arch.hpp"
#include <array>
#include <stdexcept>
#include <utility>
#include "core/ds/string_compare.hpp"

namespace {
constexpr auto isa_names = std::to_array<std::pair<pep::ISA, std::string_view>>({
    {pep::ISA::Pep8, "pep8"},
    {pep::ISA::Pep9, "pep9"},
    {pep::ISA::Pep10, "pep10"},
});
} // namespace

std::optional<pep::ISA> pep::isa_from_string(std::string_view str) {
  for (const auto &[isa, name] : isa_names)
    if (pepp::bts::ci_eq{}(name, str)) return isa;
  return std::nullopt;
}

std::string_view pep::to_string(ISA isa) {
  for (const auto &[value, name] : isa_names)
    if (value == isa) return name;
  throw std::invalid_argument("Unknown Pep ISA");
}
