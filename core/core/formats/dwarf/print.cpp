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

#include "core/formats/dwarf/print.hpp"
#include <fmt/format.h>
#include <iterator>

std::string pepp::bts::alternate_form_hex(u64 value) { return value == 0 ? "0" : fmt::format("{:#x}", value); }

namespace {
std::string operand_string(pepp::bts::OperandEncoding encoding, u64 operand) {
  using enum pepp::bts::OperandEncoding;
  switch (encoding) {
  case none: return "";
  case address: return fmt::format("{:x}", operand);
  case signed_size1: [[fallthrough]];
  case signed_size2: [[fallthrough]];
  case signed_size4: [[fallthrough]];
  case signed_size8: [[fallthrough]];
  case sleb: return fmt::format("{}", static_cast<i64>(operand));
  default: return fmt::format("{}", operand);
  }
}
} // namespace

std::string pepp::bts::to_string(const ExpressionOperation &operation) {
  const auto &[op, encodings, operands] = operation;
  auto ret = to_string(op);
  if (encodings[0] != OperandEncoding::none) ret += ": " + operand_string(encodings[0], operands[0]);
  if (encodings[1] != OperandEncoding::none) ret += " " + operand_string(encodings[1], operands[1]);
  return ret;
}

std::string pepp::bts::with_meaning(const std::string &value, const std::string &meaning) {
  return value + "\t(" + meaning + ")";
}

std::string pepp::bts::block_string(bits::span<const u8> block) {
  auto ret = fmt::format("{} byte block: ", block.size());
  for (const u8 byte : block) fmt::format_to(std::back_inserter(ret), "{:x} ", byte);
  return ret;
}
