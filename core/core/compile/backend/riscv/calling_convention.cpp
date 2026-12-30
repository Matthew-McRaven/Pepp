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
#include "core/compile/backend/riscv/calling_convention.hpp"
#include <fmt/format.h>
#include "core/compile/backend/riscv/registers.hpp"
#include "core/compile/backend/unsupported.hpp"

namespace pepp::tc::backend::riscv {

// TODO: accept aggregates, floating-point values and values of two words.
void check_word(const tac::AbiParam &param, std::string_view role) {
  if (param.aggregate) unsupported(fmt::format("{} of aggregate type", role));
  else if (param.type.encoding == tac::Encoding::Float) unsupported(fmt::format("{} of floating-point type", role));
  else if (param.type.bits > 8 * word_bytes) unsupported(fmt::format("{} wider than a word", role));
}

std::vector<ArgumentLocation> locate_arguments(const tac::Signature &signature) {
  std::vector<ArgumentLocation> ret;
  u32 stack_bytes = 0;
  for (const tac::AbiParam &param : signature.params) {
    check_word(param, "an argument");
    if (ret.size() < argument_registers.size()) ret.push_back({register_ref(argument_registers[ret.size()])});
    else {
      ret.push_back({.stack_offset = stack_bytes});
      stack_bytes += word_bytes;
    }
  }
  return ret;
}

} // namespace pepp::tc::backend::riscv
