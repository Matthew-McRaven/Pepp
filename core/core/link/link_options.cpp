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

#include "core/link/link_options.hpp"
#include <bit>
#include <charconv>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/math/bitmanip/strings.hpp"

namespace {
pepp::tc::ldscript::Script parse_builtin_script(std::string_view text) {
  pepp::tc::DiagnosticTable diag;
  auto ret = pepp::tc::ldscript::parse(diag, text);
  if (diag.count() != 0) throw std::logic_error("parse_builtin_script: malformed script");
  return ret;
}
} // namespace

pepp::tc::ldscript::Script pepp::link::default_script(bts::ElfMachineType machine) {
  if (machine != bts::ElfMachineType::EM_RISCV) return {};
  // Like GNU ld, start .data on a new page without padding the file to a page boundary.
  return parse_builtin_script(R"(ENTRY(_start)
  SECTIONS {
    . = 0x10000 + SIZEOF_HEADERS;
    .text : { *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    . = ALIGN(CONSTANT(MAXPAGESIZE)) + (. & (CONSTANT(MAXPAGESIZE) - 1));
    .data : { *(.data .data.* .srodata .srodata.* .sdata .sdata.*) }
    .bss : { *(.sbss .sbss.* .bss .bss.*) *(COMMON) }
  })");
}

pepp::tc::ldscript::Script pepp::link::pep_user_script() {
  return parse_builtin_script(R"(SECTIONS {
    . = 0;
    .text : { *(.text) }
    .rodata : { *(.rodata) }
    .data : { *(.data) }
    .bss : { *(.bss) }
  })");
}

std::optional<std::vector<std::string>> pepp::link::read_symbol_list(const std::filesystem::path &path) {
  std::ifstream file(path);
  if (!file) return std::nullopt;
  return std::vector<std::string>(std::istream_iterator<std::string>(file), {});
}

std::optional<std::pair<std::string, u64>> pepp::link::parse_section_start(std::string_view arg) {
  const auto eq = arg.find('=');
  if (eq == arg.npos || eq == 0) return std::nullopt;
  auto address = arg.substr(eq + 1);
  if (address.starts_with("0x") || address.starts_with("0X")) address.remove_prefix(2);
  u64 value = 0;
  const auto end = address.data() + address.size();
  if (const auto [ptr, ec] = std::from_chars(address.data(), end, value, 16); ec != std::errc{} || ptr != end)
    return std::nullopt;
  return std::pair{std::string(arg.substr(0, eq)), value};
}

std::optional<u64> pepp::link::parse_max_page_size(std::string_view text) {
  const auto integer = bits::ld_integer(text);
  if (!integer || (integer->value != 0 && !std::has_single_bit(integer->value))) return std::nullopt;
  return integer->value;
}
