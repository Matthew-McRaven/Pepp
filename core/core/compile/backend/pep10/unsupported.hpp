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

#include <fmt/format.h>
#include <stdexcept>
#include <string_view>

namespace pepp::tc::backend::pep10 {

// Throws std::runtime_error, which codegen_module() reports as an error in the user's program.
[[noreturn]] inline void unsupported(std::string_view what) {
  throw std::runtime_error(fmt::format("{} is not supported", what));
}

} // namespace pepp::tc::backend::pep10
