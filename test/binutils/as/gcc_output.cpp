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
#include <algorithm>
#include <array>
#include <catch.hpp>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <memory>
#include <string>
#include <variant>
#include <vector>
#include "core/driver/asmb_driver.hpp"
#include "core/formats/elf/enum_names.hpp"
#include "core/formats/elf/packed_access_relocations.hpp"
#include "core/formats/elf/packed_access_symbol.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/link/relocations.hpp"
#include "core/math/bitmanip/enums.hpp"
#include "core/math/bitmanip/strings.hpp"

#define DECLARE_BLOBS(level)                                                                                           \
  extern const uint8_t *const test_binutils_gcc_rv32_##level##_s_data;                                                 \
  extern const size_t test_binutils_gcc_rv32_##level##_s_size;                                                         \
  extern const uint8_t *const test_binutils_gcc_rv32_##level##_o_data;                                                 \
  extern const size_t test_binutils_gcc_rv32_##level##_o_size;
extern "C" {
DECLARE_BLOBS(O0)
DECLARE_BLOBS(O1)
DECLARE_BLOBS(O2)
}

namespace {
using namespace pepp::bts;
using enum SectionTypes;
using Elf = PackedElf<ElfBits::b32, ElfEndian::le>;
using Symbols = PackedSymbolReader<ElfBits::b32, ElfEndian::le>;

SectionTypes type_of(const Elf &elf, u16 index) {
  return static_cast<SectionTypes>(u32(elf.section_headers[index].sh_type));
}

// Returns one line per section, sorted by name. Unlike GNU as, Pepp adds debug sections and omits merge flags.
std::vector<std::string> sections_of(const Elf &elf) {
  const u32 merge = bits::to_underlying(SectionFlags::SHF_MERGE) | bits::to_underlying(SectionFlags::SHF_STRINGS);
  std::vector<std::string> ret;
  for (u16 it = 1; it < elf.section_headers.size(); ++it) {
    const auto type = type_of(elf, it);
    const auto &header = elf.section_headers[it];
    if (type == SHT_SYMTAB || type == SHT_STRTAB || type == SHT_RELA) continue;
    else if (section_name(elf, it).starts_with(".debug_")) continue;
    // Until it writes the file, Pepp sets sh_size only for NOBITS sections.
    const u32 size = type == SHT_NOBITS ? u32(header.sh_size) : u32(section_bytes(elf, it).size());
    ret.push_back(fmt::format("{} {} flags={:#x} size={:#x} align={}", section_name(elf, it),
                              to_string(type, ElfMachineType::EM_RISCV), u32(header.sh_flags) & ~merge, size,
                              u32(header.sh_addralign)));
  }
  std::ranges::sort(ret);
  return ret;
}

// Returns one line per named symbol, sorted by name, without the .L labels and $x symbol of GNU as.
std::vector<std::string> symbols_of(const Elf &elf) {
  std::vector<std::string> ret;
  const Symbols symbols(elf, find_named_section(elf, ".symtab"));
  for (const auto &symbol : symbols) {
    const auto name = bits::until_nul(symbols.get_symbol_name(symbol));
    if (name.empty() || name.starts_with(".L") || name.starts_with("$x")) continue;
    else if (symbol.st_type() == SymbolType::STT_SECTION) continue;
    const bool reserved = symbol.st_shndx >= bits::to_underlying(SectionIndices::SHN_LORESERVE);
    const auto section =
        reserved ? section_index_string(symbol.st_shndx) : std::string(section_name(elf, symbol.st_shndx));
    ret.push_back(fmt::format("{} {}+{:#x} size={} {} {} {}", name, section, u32(symbol.st_value), u32(symbol.st_size),
                              to_string(symbol.st_type()), to_string(symbol.st_bind()),
                              to_string(symbol.st_visibility())));
  }
  std::ranges::sort(ret);
  return ret;
}

// Returns the target of a relocation by section, since GNU as uses local symbols where Pepp uses sections.
std::string target_of(const Elf &elf, const Symbols &symbols, const PackedElfRelA<ElfBits::b32, ElfEndian::le> &rela) {
  const auto symbol = symbols.get_symbol(u32(rela.r_sym()));
  const i64 addend = i32(rela.r_addend);
  const auto type = static_cast<RelocationsRISCV>(rela.r_type());
  const std::array sub_relocations{RelocationsRISCV::R_RISCV_SUB8, RelocationsRISCV::R_RISCV_SUB16,
                                   RelocationsRISCV::R_RISCV_SUB32};
  // GNU ld adds the addend of a SUB relocation instead of subtracting it, so compare its symbol and addend separately.
  if (symbol.is_undef() || symbol.is_common() || std::ranges::contains(sub_relocations, type))
    return fmt::format("{}+{:#x}", bits::until_nul(symbols.get_symbol_name(symbol)), addend);
  return fmt::format("{}+{:#x}", section_name(elf, symbol.st_shndx), u32(symbol.st_value) + addend);
}

// Returns the relocations of a section, then its bytes relocated to 0 to erase the addends left by GNU as.
std::vector<std::string> contents_of(const Elf &elf, const char *name) {
  using enum RelocationsRISCV;
  std::vector<std::string> ret;
  const auto span = section_bytes(elf, name);
  std::vector<u8> bytes(span.begin(), span.end());
  const Symbols symbols(elf, find_named_section(elf, ".symtab"));
  if (const u16 index = find_named_section(elf, fmt::format(".rela{}", name)); index != 0)
    for (const auto &rela : PackedRelocationReader<ElfBits::b32, ElfEndian::le>(elf, index)) {
      const auto type = static_cast<RelocationsRISCV>(rela.r_type());
      // Only Pepp keeps relocations for branches within the section, whose fields are already correct.
      if (type == R_RISCV_BRANCH || type == R_RISCV_JAL) continue;
      const pepp::link::ResolvedRelocation zero{rela.r_offset, rela.r_type(), 0, 0};
      // Neither assembler stores an addend in a PCREL_LO12 field, and relocating one needs its PCREL_HI20.
      if (type != R_RISCV_PCREL_LO12_I && type != R_RISCV_PCREL_LO12_S)
        CHECK(!pepp::link::apply_relocation<ElfBits::b32, ElfEndian::le>(ElfMachineType::EM_RISCV, 0, bytes, zero));
      ret.push_back(fmt::format("{:#x} {} {}", u32(rela.r_offset),
                                relocation_type_string(rela.r_type(), ElfMachineType::EM_RISCV),
                                target_of(elf, symbols, rela)));
    }
  std::ranges::sort(ret);
  ret.push_back(fmt::format("{:02x}", fmt::join(bytes, " ")));
  return ret;
}

std::string text_of(const uint8_t *data, size_t size) { return {reinterpret_cast<const char *>(data), size}; }

void check_level(const std::string &source, const std::string &object) {
  auto result = pepp::tc::assemble_riscv({}, {}, source);
  REQUIRE(result.ok());
  const Elf &ours = *std::get<std::unique_ptr<PackedGrowableElfFile<ElfBits::b32, ElfEndian::le>>>(result.elf()->elf);
  const auto input = open_input_elf(std::make_shared<BufferSource>(std::vector<char>(object.begin(), object.end())));
  const Elf &gnu = *std::get<std::unique_ptr<PackedInputElfFile<ElfBits::b32, ElfEndian::le>>>(input);
  CHECK(sections_of(ours) == sections_of(gnu));
  CHECK(symbols_of(ours) == symbols_of(gnu));
  for (u16 it = 1; it < gnu.section_headers.size(); ++it) {
    if (type_of(gnu, it) != SHT_PROGBITS && type_of(gnu, it) != SHT_RISCV_ATTRIBUTES) continue;
    const std::string name(section_name(gnu, it));
    INFO(name);
    CHECK(contents_of(ours, name.c_str()) == contents_of(gnu, name.c_str()));
  }
}
} // namespace

#define CHECK_LEVEL(level)                                                                                             \
  check_level(text_of(test_binutils_gcc_rv32_##level##_s_data, test_binutils_gcc_rv32_##level##_s_size),               \
              text_of(test_binutils_gcc_rv32_##level##_o_data, test_binutils_gcc_rv32_##level##_o_size))

TEST_CASE("Assemble the output of GCC", "[scope:core][scope:core.langs][kind:int][arch:rv]") {
  SECTION("-O0") { CHECK_LEVEL(O0); }
  SECTION("-O1") { CHECK_LEVEL(O1); }
  SECTION("-O2") { CHECK_LEVEL(O2); }
}
