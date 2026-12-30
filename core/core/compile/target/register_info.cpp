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
#include "core/compile/target/register_info.hpp"
#include "core/arch/riscv/isa/rv_base.hpp"

namespace pepp::tc {

std::string_view register_name(Architecture arch, u32 number) noexcept {
  const bool exists = arch == Architecture::RISCV && number < riscv::ABINAMES.size();
  return exists ? riscv::ABINAMES[number] : std::string_view{};
}

std::optional<u32> find_register(Architecture arch, std::string_view name) noexcept {
  return arch == Architecture::RISCV ? riscv::parse_register(name) : std::nullopt;
}

} // namespace pepp::tc
