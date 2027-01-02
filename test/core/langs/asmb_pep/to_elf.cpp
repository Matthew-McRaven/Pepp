/*
 * Copyright (c) 2023-2024 J. Stanley Warford, Matthew McRaven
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
#include <elfio/elfio.hpp>
#include <iterator>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include "asmb_parser.hpp"
#include "core/arch/pepx/asmb/pep10.hpp"
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/backend/symbols.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/ir_machine/line/empty.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/driver/executable.hpp"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/rnglists.hpp"
#include "core/formats/dwarf/symbols.hpp"
#include "core/formats/elf/enums.hpp"
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/asmb/ir_program.hpp"
#include "core/langs/asmb/listing.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb/streamer.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"
#include "core/langs/asmb_pep/ir_visitor.hpp"
#include "core/langs/asmb_pep/object_code.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace {
// Numbering a listing needs no source text.
std::string no_text(const pepp::tc::MachineIR &) { return {}; }

// Serialize to bytes and re-read via ELFIO
ELFIO::elfio read_back(pepp::tc::asmb::ElfResult &result) {
  const auto bytes = pepp::tc::asmb::elf_bytes(result);
  std::istringstream in(std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
  ELFIO::elfio elf;
  REQUIRE(elf.load(in));
  return elf;
}
// The contents of a PROGBITS section, which must exist.
bits::span<const u8> bytes_of(ELFIO::elfio &elf, const char *name) {
  const auto *sec = elf.sections[name];
  REQUIRE(sec != nullptr);
  CHECK(sec->get_type() == ELFIO::SHT_PROGBITS);
  return bits::span<const u8>(reinterpret_cast<const u8 *>(sec->get_data()), static_cast<size_t>(sec->get_size()));
}

struct Symbol {
  std::string name;
  unsigned char bind, type;
  ELFIO::Elf_Half shndx;
  ELFIO::Elf64_Addr value;
  bool operator==(const Symbol &) const = default;
};

std::vector<Symbol> symbols_of(ELFIO::elfio &elf) {
  auto *symtab = elf.sections[".symtab"];
  REQUIRE(symtab != nullptr);
  ELFIO::symbol_section_accessor accessor(elf, symtab);
  std::vector<Symbol> ret;
  for (ELFIO::Elf_Xword it = 0; it < accessor.get_symbols_num(); ++it) {
    Symbol got;
    ELFIO::Elf_Xword size;
    unsigned char other;
    REQUIRE(accessor.get_symbol(it, got.name, got.value, size, got.bind, got.type, got.shndx, other));
    ret.push_back(std::move(got));
  }
  return ret;
}

// Find a symbol by name, asserting that it exists.
const Symbol &symbol_named(const std::vector<Symbol> &symbols, std::string_view name) {
  const auto it = std::ranges::find(symbols, name, &Symbol::name);
  REQUIRE(it != symbols.end());
  return *it;
}

using asmb_test::data;
// First line is empty!!
static const auto ex1 = R"(
.SECTION ".text", "rwx"
bye:LDWA 10,d
.SECTION ".data", "rw"
world:.block 30
hi:.word 10
.SECTION ".text", "rwx"
cruel:BR 0
.SECTION "memvec", "rw"
World:.BYTE 0
.BYTE 0
)";
struct Rela {
  ELFIO::Elf64_Addr offset;
  std::string symbol;
  unsigned type;
  ELFIO::Elf_Sxword addend;
  bool operator==(const Rela &) const = default;
};

std::vector<Rela> relocations_of(ELFIO::elfio &elf, const std::string &name, const std::vector<Symbol> &symbols) {
  auto *section = elf.sections[name];
  REQUIRE(section != nullptr);
  ELFIO::relocation_section_accessor accessor(elf, section);
  std::vector<Rela> ret;
  for (ELFIO::Elf_Xword it = 0; it < accessor.get_entries_num(); ++it) {
    Rela rel;
    ELFIO::Elf_Word symbol;
    REQUIRE(accessor.get_entry(it, rel.offset, symbol, rel.type, rel.addend));
    const auto &sym = symbols.at(symbol);
    // Like readelf, name a section symbol after its section.
    rel.symbol = sym.type == ELFIO::STT_SECTION ? elf.sections[sym.shndx]->get_name() : sym.name;
    ret.push_back(std::move(rel));
  }
  return ret;
}

// Every stage of assembling a Pep/10 `source`, for tests which inspect more than the ELF.
struct Assembled {
  // Owns the context that the lines and tables point into, so it must outlive them. Null unless assemble() sets it.
  std::unique_ptr<pepp::tc::asmb::Context> context;
  std::vector<pepp::tc::MachineIR *> code; // Flattened, in source order.
  pepp::tc::asmb_pep::SectionAnalysisResults split;
  pepp::tc::asmb::AddressTable addresses;
  pepp::tc::asmb::ProgramObjectCodeResult object_code;
  pepp::tc::asmb::Listing listing; // Rows have no source text.
  pepp::tc::asmb::ElfResult elf;
};
struct Options {
  bool listing = false; // Write the listing line program.
};

// Assemble macro-flattened lines into an ELF.
Assembled assemble_lines(pepp::tc::asmb::Context &ctx, pepp::tc::DiagnosticTable &diag,
                         std::vector<pepp::tc::MachineIR *> code, Options options) {
  using namespace pepp::tc;
  using namespace pepp::bts;
  Assembled ret{.code = std::move(code)};
  ret.split = asmb_pep::split_to_sections(diag, ret.code);
  ret.addresses = asmb_pep::assign_addresses(diag, ret.split.sections);
  asmb::assign_symbol_sizes(diag, ret.code, ctx.symbol_table());
  ret.object_code = asmb_pep::to_object_code(diag, ret.addresses, ret.split.sections, ctx.symbol_table());
  std::string messages;
  for (const auto &[_, diagnostic] : diag) messages += diagnostic.message + "\n";
  INFO(messages);
  REQUIRE(diag.count() == 0);

  ret.listing = layout_listing(asmb::ListingKind::Assembler, asmb_pep::listing_style, "listing", ret.code,
                               ret.addresses, no_text);
  const auto listings =
      options.listing ? bits::span<const asmb::Listing>(&ret.listing, 1) : bits::span<const asmb::Listing>();
  ret.elf = asmb_pep::to_elf(ret.split.sections, ret.addresses, ret.object_code, ctx.symbol_table(), ret.split.mmios,
                             {}, {}, ElfMachineType::EM_PEP10, listings);
  return ret;
}

Assembled assemble(const char *source, Options options = {}) {
  using namespace pepp::tc;
  DiagnosticTable diag;
  auto context = std::make_unique<asmb::Context>();
  auto &ctx = *context;
  auto p = asmb_pep::Parser(ctx, support::SeekableData{source});
  auto ret = assemble_lines(ctx, diag, asmb::flatten_macros(ctx, p.parse(diag)), options);
  ret.context = std::move(context);
  return ret;
}
} // namespace

TEST_CASE("Pepp ASM object code elf", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:*]") {
  using Parser = pepp::tc::asmb_pep::Parser;
  using namespace pepp::tc;
  SECTION("No ORG") {
    auto a = assemble(ex1, {.listing = true});
    REQUIRE(a.code.size() == 11);
    CHECK(dynamic_cast<EmptyLine *>(a.code[0]));
    CHECK(dynamic_cast<SectionDirective *>(a.code[1]));
    CHECK(dynamic_cast<SectionDirective *>(a.code[3]));
    CHECK(dynamic_cast<SectionDirective *>(a.code[6]));
    CHECK(dynamic_cast<SectionDirective *>(a.code[8]));
    const auto &sections = a.split.sections;
    REQUIRE(sections.size() == 3);
    auto elf = read_back(a.elf);
    std::ostringstream streamed;
    pepp::tc::asmb::write_elf(a.elf, streamed);
    const auto bytes = pepp::tc::asmb::elf_bytes(a.elf);
    CHECK(streamed.str() == std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
    for (const auto &[desc, _] : sections) {
      INFO(desc.name);
      const auto *sec = elf.sections[desc.name];
      REQUIRE(sec != nullptr);
      CHECK(sec->get_address() == 0);
    }

    // .debug_line holds two DWARF 5 units, each mapping addresses back to 1-indexed lines.
    const auto encoded = bytes_of(elf, pepp::tc::asmb::debugLineSection);
    const auto source_unit = pepp::bts::parse_line_program_unit<pepp::bts::ElfEndian::be>(encoded, 0);
    REQUIRE(source_unit.has_value());
    CHECK(source_unit->header.address_size == 2);
    CHECK(source_unit->header.files[0].path == pepp::tc::asmb::debugLineSourceFile);
    // The listing unit follows the source unit in the same section.
    const auto listing_unit =
        pepp::bts::parse_line_program_unit<pepp::bts::ElfEndian::be>(encoded, source_unit->next_unit);
    REQUIRE(listing_unit.has_value());
    CHECK(listing_unit->header.files[0].path == "listing");
    CHECK(listing_unit->next_unit == encoded.size());
    const auto input = pepp::tc::asmb::to_input_elf(a.elf);
    const auto tables = std::visit([](const auto &file) { return pepp::bts::read_line_tables(*file); }, input);
    REQUIRE(tables.has_value());
    REQUIRE(tables->size() == 2);
    // Each sequence is relocated against its section, so no row is absolute.
    const auto abs = bits::to_underlying(pepp::bts::SectionIndices::SHN_ABS);
    for (const auto &[_, table] : *tables)
      CHECK(std::ranges::none_of(table.rows(), [&](const auto &row) { return row.section == abs; }));
  }
  SECTION("A leading .SECTION does not create an empty implicit section") {
    auto a = assemble(R"(
      .SECTION ".data","rwx"
      test:BR 10,i)");
    const auto &sections = a.split.sections;
    // The blank first line joins .data instead of forcing an empty .text into existence.
    REQUIRE(sections.size() == 1);
    CHECK(sections[0].descriptor.name == ".data");
    auto elf = read_back(a.elf);
    CHECK(elf.sections[".data"] != nullptr);
    CHECK(elf.sections[".text"] == nullptr);
  }
  SECTION("Generate NOTE sections for MMIOs") {
    auto a = assemble(R"(
      .INPUT charIn
      .OUTPUT charOut
      charIn: .BLOCK 1
      charOut: .BLOCK 1
      .SIZE charIn, 0x10000)");
    auto elf = read_back(a.elf);
    REQUIRE(elf.sections[asmb::mmioNoteSection] != nullptr);
    CHECK(elf.sections[asmb::mmioNoteSection]->get_type() == ELFIO::SHT_NOTE);
    const auto input = to_input_elf(a.elf);
    const auto ios = std::visit([](const auto &file) { return asmb::MMIONoteReader(*file).declarations(); }, input);
    REQUIRE(ios.size() == 2);
    CHECK(ios[0].name == "charIn");
    CHECK(ios[0].type == asmb::IO::Type::kInput);
    CHECK(ios[0].minOffset == 0);
    CHECK(ios[0].maxOffset == 0xFFFF);
    CHECK(ios[1].name == "charOut");
    CHECK(ios[1].type == asmb::IO::Type::kOutput);
    CHECK(ios[1].minOffset == 1);
    CHECK(ios[1].maxOffset == 1);
  }
  SECTION("An explicitly empty section is still emitted") {
    auto a = assemble(R"(
      main:LDWA 5,i
      .SECTION "scratch","rw"
      .SECTION ".data","rw"
      val:.BLOCK 2)");
    const auto &sections = a.split.sections;
    REQUIRE(sections.size() == 3);
    auto elf = read_back(a.elf);
    const auto *scratch = elf.sections["scratch"];
    REQUIRE(scratch != nullptr);
    CHECK(scratch->get_size() == 0);
    const auto *data = elf.sections[".data"];
    REQUIRE(data != nullptr);
    // Skipping empty sections used to shift every later index; val must still point at .data.
    CHECK(symbol_named(symbols_of(elf), "val").shndx == data->get_index());
  }
  SECTION("relocations with undefined symbols") {
    auto a = assemble(R"(
			a:.BLOCK 2
			.EXPORT a
			LDWA i,i
      .BYTE i
      .WORD d
		  .SECTION ".data","rwx"
			LDWA a,i
			LDWA d,d
)");
    const auto &sections = a.split.sections;
    auto elf = read_back(a.elf);
    const auto symbols = symbols_of(elf);
    // The null symbol and a section symbol per section, then per reserved DWARF section, are local. a is global via
    // .EXPORT, while d and i are global because they are undefined.
    const auto named = 1 + sections.size() + asmb::debugSections.size();
    REQUIRE(symbols.size() == named + 3);
    CHECK(symbols[0].name.empty());
    // Every section gets one, in order, so prog section i is symbol [1 + i]
    for (u32 it = 0; it < sections.size(); ++it) {
      INFO(sections[it].descriptor.name);
      const auto &sym = symbols.at(1 + it);
      CHECK(sym.name.empty());
      CHECK(sym.type == ELFIO::STT_SECTION);
      CHECK(sym.bind == ELFIO::STB_LOCAL);
      CHECK(sym.shndx == elf.sections[sections[it].descriptor.name]->get_index());
    }
    for (size_t it = 0; it < asmb::debugSections.size(); ++it) {
      INFO(asmb::debugSections[it]);
      CHECK(symbols.at(1 + sections.size() + it).type == ELFIO::STT_SECTION);
      CHECK(symbols.at(1 + sections.size() + it).shndx == elf.sections[asmb::debugSections[it]]->get_index());
    }
    CHECK(symbols[named].name == "a");
    CHECK(symbols[named].bind == ELFIO::STB_GLOBAL);
    CHECK(symbols[named].shndx == elf.sections[".text"]->get_index());
    CHECK(symbols[named + 1].name == "d");
    CHECK(symbols[named + 1].bind == ELFIO::STB_GLOBAL);
    CHECK(symbols[named + 1].shndx == ELFIO::SHN_UNDEF);
    CHECK(symbols[named + 2].name == "i");
    CHECK(symbols[named + 2].bind == ELFIO::STB_GLOBAL);
    CHECK(symbols[named + 2].shndx == ELFIO::SHN_UNDEF);
    CHECK(elf.sections[".symtab"]->get_info() == named); // One past the last local.
    // The source unit declares each undefined symbol, so a debugger can match it to another unit's definition.
    const auto input = to_input_elf(a.elf);
    std::visit(
        [](const auto &file) {
          const auto units = read_symbols(*file);
          REQUIRE(units.has_value());
          CHECK(units->front().declarations == std::vector<std::string_view>{"d", "i"});
        },
        input);

    using enum pepp::bts::RelocationsPep;
    // Offsets are of the patched operand specifier, not instruction specifier
    CHECK(relocations_of(elf, ".rela.text", symbols) ==
          std::vector<Rela>{{3, "i", bits::to_underlying(R_PEP10_ABS16), 0},
                            {5, "i", bits::to_underlying(R_PEP10_ABS8), 0},
                            {6, "d", bits::to_underlying(R_PEP10_ABS16), 0}});
    // a is global, so it is relocated against itself rather than as an offset into .text.
    CHECK(relocations_of(elf, ".rela.data", symbols) ==
          std::vector<Rela>{{1, "a", bits::to_underlying(R_PEP10_ABS16), 0},
                            {4, "d", bits::to_underlying(R_PEP10_ABS16), 0}});
    for (const auto *name : {".rela.text", ".rela.data"}) {
      INFO(name);
      const auto *rela = elf.sections[name];
      CHECK(rela->get_type() == ELFIO::SHT_RELA);
      CHECK(rela->get_link() == elf.sections[".symtab"]->get_index());
    }
    CHECK(elf.sections[".rela.text"]->get_info() == elf.sections[".text"]->get_index());
    CHECK(elf.sections[".rela.data"]->get_info() == elf.sections[".data"]->get_index());
  }
  SECTION("relocations with defined symbols") {
    auto a = assemble(R"(
			c:.EQUATE 5
			.BLOCK 1
			l:.WORD 0
			LDWA l,d
			LDWA c,i
			LDWA m,d
		  .SECTION ".data","rw"
			.BLOCK 2
			m:.WORD 0
			.WORD l
			.BYTE l
			.WORD c
			.WORD m
)");
    auto elf = read_back(a.elf);
    const auto symbols = symbols_of(elf);
    // Section symbols hold their section's address
    for (const auto &sym : symbols) {
      if (sym.type != ELFIO::STT_SECTION) continue;
      INFO(elf.sections[sym.shndx]->get_name());
      CHECK(sym.value == elf.sections[sym.shndx]->get_address());
    }

    using enum pepp::bts::RelocationsPep;
    // Locals are offsets from their section's symbol. The constant c never moves.
    CHECK(relocations_of(elf, ".rela.text", symbols) ==
          std::vector<Rela>{{4, ".text", bits::to_underlying(R_PEP10_ABS16), 1},
                            {10, ".data", bits::to_underlying(R_PEP10_ABS16), 2}});
    CHECK(relocations_of(elf, ".rela.data", symbols) ==
          std::vector<Rela>{{4, ".text", bits::to_underlying(R_PEP10_ABS16), 1},
                            {6, ".text", bits::to_underlying(R_PEP10_ABS8), 1},
                            {9, ".data", bits::to_underlying(R_PEP10_ABS16), 2}});
  }
  SECTION("relocations with symbol + constant") {
    DiagnosticTable diag;
    asmb::Context ctx;
    auto p = Parser(ctx, data(R"(
			c:.EQUATE 5
			.BLOCK 1
			l:.WORD 0
			LDWA l+3,d
			LDWA 2 + u,d
			LDWA c+1,i
			LDWA u + -2,d
			LDWA l - 1,d
			LDWA u - 2,d
			LDWA 1 + l - 4,d
			.WORD l + 2
)"));
    auto code = pepp::tc::asmb::flatten_macros(ctx, p.parse(diag));
    // A compiler builds a reference with an addend without parsing one.
    const asmb::SymbolReference reference{.target = {.symbol = ctx.symbol_table().reference("u"), .addend = 6},
                                          .size = 2};
    code.push_back(ctx.make_line<LiteralDirective>(LiteralDirective::Which::Byte2, reference));
    const asmb::SymbolReference wide_reference{.target = reference.target, .size = 4};
    code.push_back(ctx.make_line<LiteralDirective>(LiteralDirective::Which::Byte4, wide_reference));
    auto a = assemble_lines(ctx, diag, std::move(code), {});
    auto elf = read_back(a.elf);
    const auto symbols = symbols_of(elf);

    using enum pepp::bts::RelocationsPep;
    // The constant is added to the addend ELF derives for the symbol: l is 1 past its section symbol. The constant c
    // never moves, so c+1 is not relocated; its sum is simply stored.
    CHECK(relocations_of(elf, ".rela.text", symbols) ==
          std::vector<Rela>{{4, ".text", bits::to_underlying(R_PEP10_ABS16), 1 + 3},
                            {7, "u", bits::to_underlying(R_PEP10_ABS16), 2},
                            {13, "u", bits::to_underlying(R_PEP10_ABS16), -2},
                            {16, ".text", bits::to_underlying(R_PEP10_ABS16), 1 - 1},
                            {19, "u", bits::to_underlying(R_PEP10_ABS16), -2},
                            {22, ".text", bits::to_underlying(R_PEP10_ABS16), 1 + 1 - 4},
                            {24, ".text", bits::to_underlying(R_PEP10_ABS16), 1 + 2},
                            {26, "u", bits::to_underlying(R_PEP10_ABS16), 6},
                            {28, "u", bits::to_underlying(R_PEP10_ABS32), 6}});
    const auto *text = elf.sections[".text"]->get_data();
    CHECK(static_cast<u8>(text[9]) == 0xC0); // LDWA c+1,i
    CHECK(static_cast<u8>(text[10]) == 0x00);
    CHECK(static_cast<u8>(text[11]) == 0x06);
  }
  SECTION("location counters") {
    // The second . aliases the label on its line.
    auto a = assemble("LDWA 0,i\nBR .\nl: BR . + 3");
    auto elf = read_back(a.elf);
    const auto symbols = symbols_of(elf);

    const auto *text = elf.sections[".text"]->get_data();
    CHECK(static_cast<u8>(text[4]) == 0x00); // BR .
    CHECK(static_cast<u8>(text[5]) == 0x03);
    CHECK(static_cast<u8>(text[7]) == 0x00); // BR . + 3
    CHECK(static_cast<u8>(text[8]) == 0x09);
    // . moves with its section, like a label.
    using enum pepp::bts::RelocationsPep;
    CHECK(relocations_of(elf, ".rela.text", symbols) ==
          std::vector<Rela>{{4, ".text", bits::to_underlying(R_PEP10_ABS16), 3},
                            {7, ".text", bits::to_underlying(R_PEP10_ABS16), 6 + 3}});
    // Location counters are serialized to ELF file
    for (const auto &symbol : symbols) CHECK(!symbol.name.starts_with("<."));
  }
  SECTION("operands referencing symbols must be symbol [+ constant]") {
    const auto diagnostics = [&](const char *source) {
      pepp::tc::DiagnosticTable diag;
      pepp::tc::asmb::Context ctx;
      auto p = Parser(ctx, data(source));
      auto results = p.parse(diag);
      REQUIRE(diag.count() == 0);
      auto code = pepp::tc::asmb::flatten_macros(ctx, results);
      auto split = pepp::tc::asmb_pep::split_to_sections(diag, code);
      const auto addresses = pepp::tc::asmb_pep::assign_addresses(diag, split.sections);
      (void)pepp::tc::asmb_pep::to_object_code(diag, addresses, split.sections, ctx.symbol_table());
      return diag.count();
    };
    CHECK(diagnostics("a:.BLOCK 1\nLDWA a,d\nLDWA a + 1,d\nLDWA 1 + a,d\nLDWA 1 + 2,d") == 0);
    CHECK(diagnostics("a:.BLOCK 1\nLDWA a - 1,d\nm:.EQUATE 1 + 2") == 0);
    CHECK(diagnostics("a:.BLOCK 1\nb:.BLOCK 1\nLDWA a + b,d") == 1);
    CHECK(diagnostics("a:.BLOCK 1\nb:.BLOCK 1\nLDWA a - b,d") == 1);
    CHECK(diagnostics("a:.BLOCK 1\nLDWA 1 - a,d") == 1);       // A - S is not a valid relocation type.
    CHECK(diagnostics("a:.BLOCK 1\nLDWA a + 0x10000,d") == 1); // The constant is wider than an address.
    // Literals and equates combine into one addend.
    CHECK(diagnostics("k:.EQUATE 4\na:.BLOCK 1\nLDWA 1 + a - k * 3,d") == 0);
    CHECK(diagnostics("a:.BLOCK 1\nLDWA (a + 1) * 2,d") == 1); // A scaled symbol cannot be relocated.
  }
}

TEST_CASE("Pepp ASM local labels", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:pep10]") {
  using namespace pepp::tc;
  DiagnosticTable diag;
  asmb::Context ctx;
  auto source_parser = asmb_pep::Parser(ctx, data("BR 0\nBR 0\nLDWA 0,s\nBR 0"));
  auto code = pepp::tc::asmb::flatten_macros(ctx, source_parser.parse(diag));
  REQUIRE(code.size() == 4);
  const auto reference = [](pepp::core::symbol::Entry *label, i64 addend = 0) {
    return asmb::SymbolReference{.target = {.symbol = label, .addend = addend}, .size = 2};
  };
  const auto declare = [&ctx](pepp::core::symbol::Entry *label) {
    return ctx.make_line<SymbolLine>(SymbolDeclaration{label});
  };
  auto *backward = ctx.local_symbol();
  auto *forward = ctx.local_symbol();
  auto *equate = ctx.local_symbol();
  auto *dropped = ctx.local_symbol();
  // Give the equate a value, as a parsed .EQUATE does.
  equate->value = pepp::core::symbol::Constant{8, 2};
  const auto operand_of = [&](std::size_t index) -> asmb::Operand & {
    return static_cast<asmb_pep::InstructionLine &>(*code[index]).instruction.operand;
  };
  // Operand 3 sits on a line erased below.
  operand_of(0) = reference(forward);
  operand_of(1) = reference(backward);
  operand_of(2) = reference(equate, 2);
  operand_of(3) = reference(dropped);
  code.insert(code.begin() + 1, declare(forward));
  code.insert(code.begin(), declare(backward));
  // A label declared and referenced only on erased lines leaves no .symtab entry.
  code.push_back(declare(dropped));
  code.erase(code.end() - 2, code.end());
  code.push_back(ctx.make_line<EquateDirective>(SymbolDeclaration{equate}, asmb::Immediate{.value = 8, .size = 2}));
  std::string text;
  for (const auto &line : asmb_pep::format_source(pep::pep10::dialect(), code)) text += line + "\n";

  const std::vector<u8> expected{0x24, 0x00, 0x03, 0x24, 0x00, 0x00, 0xC3, 0x00, 0x0A};
  const auto text_bytes = [&](Assembled assembled) {
    auto elf = read_back(assembled.elf);
    for (const auto &symbol : symbols_of(elf)) CHECK(!symbol.name.starts_with(".L"));
    const auto *section = elf.sections[".text"]->get_data();
    return std::vector<u8>(section, section + expected.size());
  };
  CHECK(text_bytes(assemble_lines(ctx, diag, std::move(code), {})) == expected);
  CHECK(text_bytes(assemble(text.c_str())) == expected);
}

TEST_CASE("Grouping lines into a function", "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  using namespace pepp::tc;
  asmb::Context ctx;
  asmb::Streamer<asmb_pep::Instruction> writer(ctx);
  const auto source = ctx.sources().find_or_add("group.c");
  const auto location_of = [source](u32 line) {
    return support::SourceLocation{source, {support::Location{line, 0}, support::Location{line, 4}}};
  };
  const asmb_pep::Instruction ret{.row = pep::row_of(pep::pep10::instructions, "RET"), .mode = pep::AddrMode::Unary};
  writer.set_current_location(location_of(0));
  writer.append_comment("outside");
  writer.set_current_location(location_of(1));
  writer.append_label(ctx.local_symbol());
  writer.set_current_location(location_of(2));
  writer.append_instruction(ret);
  writer.set_current_location(location_of(3));
  writer.append_instruction(ret);
  const std::vector<MachineIR *> ungrouped(ctx.lines().begin(), ctx.lines().end());
  const auto text = asmb_pep::format_source(pep::pep10::dialect(), ctx.lines());

  ctx.make_function(1);
  REQUIRE(ctx.lines().size() == 2);
  CHECK(asmb_pep::format_source(pep::pep10::dialect(), ctx.lines()) == text);
  const auto expanded = asmb::flatten_macros(ctx, ctx.lines());
  CHECK(std::ranges::equal(expanded, ctx.lines()));
  const auto flat = asmb::flatten_functions(expanded);
  REQUIRE(flat == ungrouped);
  for (u32 i = 0; i < flat.size(); ++i) CHECK(flat[i]->location == location_of(i));
}

TEST_CASE("Listings work as expected when re-opening sections",
          "[scope:core][scope:core.langs][kind:unit][arch:pep10]") {
  const auto source = R"(         .SECTION "text", "rx"
         LDWA    1,i
         .SECTION "data", "rw"
x:       .WORD   5
         .SECTION "text", "rx"
         RET
)";
  const std::string name = "reopen.pep";
  pepp::tc::ExecutableSpec spec;
  spec.sources.push_back(pepp::tc::AssemblySource{
      name, pepp::tc::Pep10DriverOptions{}, {.listings = {pepp::tc::asmb::ListingKind::Assembler}}, source});
  spec.link.inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep_user_script()}});
  auto result = pepp::tc::assemble_and_link(std::move(spec));
  REQUIRE(result.ok());
  const auto listing = result.listing(0);
  REQUIRE(listing.has_value());
  const auto input = result.open();
  const auto tables = std::visit([](const auto &file) { return pepp::bts::read_line_tables(*file); }, input);
  REQUIRE(tables.has_value());
  // The source's line table is keyed by its AssemblySource name.
  REQUIRE(tables->count(name) == 1);
  const auto stops = tables->find(name)->second.find_line(6);
  REQUIRE(!stops.empty());
  const auto &stop = *stops.begin();
  const auto &listing_name = result.assemblies[0].listings.at(pepp::tc::asmb::ListingKind::Assembler).file;
  REQUIRE(tables->count(listing_name) == 1);
  const auto &listing_table = tables->find(listing_name)->second;
  const auto *listed = listing_table.find_address(stop.section, stop.start);
  REQUIRE(listed != nullptr);
  REQUIRE(listed->line <= listing->size());
  CHECK((*listing)[listed->line - 1].find("RET") != std::string::npos);
}

TEST_CASE("Listing line program rows match printout", "[scope:core][scope:core.langs][kind:int][arch:pep9]") {
  using namespace pepp::tc;
  auto result = assemble_pep9(Pep9DriverOptions{}, {.listings = {asmb::ListingKind::Assembler}}, R"(LDWA 1,i
.BLOCK 6
.BURN 0xFFFF
RET
)");
  REQUIRE(result.ok());
  const auto input = to_input_elf(*result.elf());
  const auto tables = std::visit([](const auto &file) { return read_line_tables(*file); }, input);
  REQUIRE(tables.has_value());
  const auto &listing_name = result.listings.at(asmb::ListingKind::Assembler).file;
  REQUIRE(tables->count(listing_name) == 1);
  const auto rows = tables->find(listing_name)->second.rows();
  // Lines before .BURN keep their addresses but do not print object code, so they have no length or continuation rows.
  const u16 text = asmb::SectionDescriptor::section_base_index;
  CHECK(std::vector<pepp::bts::LineRow>(rows.begin(), rows.end()) ==
        std::vector<pepp::bts::LineRow>{{1, text, 0, 0}, {2, text, 3, 3}, {4, text, 9, 10}});
  const auto listing = result.listing();
  REQUIRE(listing.has_value());
  REQUIRE(listing->size() >= 4);
  CHECK((*listing)[3].find("RET") != std::string::npos);
}

TEST_CASE("Hex and binary listings", "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  using namespace pepp::tc;
  const FormattingOptions formatting{
      .listings = {asmb::ListingKind::Assembler, asmb::ListingKind::Hex, asmb::ListingKind::Binary}};
  auto result =
      assemble_pep10(Pep10DriverOptions{}, formatting, "LDWA 1,i ;Load one\n;Only a comment\n\nRET\n.BLOCK 5 ;five\n");
  REQUIRE(result.ok());
  // Each listing has its own line table, named after the source.
  const auto tables =
      std::visit([](const auto &file) { return read_line_tables(*file); }, to_input_elf(*result.elf()));
  REQUIRE(tables.has_value());
  for (const auto *name : {"source", "source.pepl", "source.peph", "source.pepb"}) CHECK(tables->count(name) == 1);
  for (const auto &[kind, listing] : result.listings)
    if (const auto it = tables->find(listing.file); it != tables->end())
      CHECK(std::ranges::equal(it->second.rows(), listing.rows));
  // The hex and binary listings omit the line holding only a comment, but keep the blank line. Continuation rows keep
  // their padding.
  const auto hex = result.listing(asmb::ListingKind::Hex);
  REQUIRE(hex.has_value());
  CHECK(*hex == std::vector<std::string>{"0000     C00001 ;Load one", "", "0003     01", "0004     000000 ;five",
                                         "         0000  "});
  const auto binary = result.listing(asmb::ListingKind::Binary);
  REQUIRE(binary.has_value());
  CHECK(*binary == std::vector<std::string>{"0000     1100 0000 0000 0000 0000 0001", "", "0003     0000 0001",
                                            "0004     0000 0000 0000 0000 0000 0000",
                                            "         0000 0000 0000 0000       "});
}

TEST_CASE("Listings are dervied from ELF", "[scope:core][scope:core.langs][kind:int][arch:pep10]") {
  using namespace pepp::tc;
  using namespace pepp::bts;
  auto a = assemble("LDWA 1,i\nRET\n", {.listing = true});
  auto &file = *std::get<std::unique_ptr<PackedGrowableElfBE32>>(a.elf.elf);
  const auto data_of = [&](const char *name) { return file.section_data[find_named_section(file, name)]; };
  const auto listing = [&] {
    auto ret = format_listing(to_input_elf(a.elf), a.listing);
    REQUIRE(ret.has_value());
    return *ret;
  };
  CHECK(listing() == std::vector<std::string>{"0000  C00001 ", "0003  01     "});

  SECTION("Object code comes from section data") {
    auto text = data_of(".text");
    text->get(0, text->size())[1] = 0xAB;
    CHECK(listing() == std::vector<std::string>{"0000  C0AB01 ", "0003  01     "});
  }
}

TEST_CASE("Relocatable assembler output", "[scope:core][scope:core.langs][kind:int][arch:*]") {
  using namespace pepp::tc;
  using namespace pepp::bts;
  const auto rel = ElfFileType::ET_REL;

  SECTION("Pep/10") {
    auto result =
        assemble_pep10(Pep10DriverOptions{}, {.listings = {asmb::ListingKind::Assembler}}, R"(.SECTION ".text","rx"
main:LDWA 1,i
mid:
loop:BR loop
LDWA x,d
.SECTION ".data","rw"
.BLOCK 2
x:.WORD loop
)");
    REQUIRE(result.ok());
    auto elf = read_back(*result.elf());
    CHECK(elf.get_type() == bits::to_underlying(rel));
    CHECK(elf.segments.size() == 0);
    const auto text = static_cast<u16>(elf.sections[".text"]->get_index());
    const auto data_section = static_cast<u16>(elf.sections[".data"]->get_index());
    CHECK(elf.sections[".text"]->get_address() == 0);
    CHECK(elf.sections[".data"]->get_address() == 0);

    const auto symbols = symbols_of(elf);
    const auto offset_of = [&](std::string_view name) {
      const auto &symbol = symbol_named(symbols, name);
      return std::pair{symbol.shndx, symbol.value};
    };
    CHECK(offset_of("main") == std::pair{text, ELFIO::Elf64_Addr{0}});
    CHECK(offset_of("loop") == std::pair{text, ELFIO::Elf64_Addr{3}});
    CHECK(offset_of("x") == std::pair{data_section, ELFIO::Elf64_Addr{2}});
    for (const auto &symbol : symbols)
      if (symbol.type == ELFIO::STT_SECTION) CHECK(symbol.value == 0);

    const auto abs16 = bits::to_underlying(RelocationsPep::R_PEP10_ABS16);
    const auto abs32 = bits::to_underlying(RelocationsPep::R_PEP10_ABS32);
    CHECK(relocations_of(elf, ".rela.text", symbols) ==
          std::vector<Rela>{{4, ".text", abs16, 3}, {7, ".data", abs16, 2}});
    CHECK(relocations_of(elf, ".rela.data", symbols) == std::vector<Rela>{{2, ".text", abs16, 3}});

    // The source unit, then the listing unit, each with one sequence per section starting at offset 0.
    const auto rela_line = std::string(".rela") + asmb::debugLineSection;
    REQUIRE(elf.sections[rela_line] != nullptr);
    CHECK(elf.sections[rela_line]->get_info() == elf.sections[asmb::debugLineSection]->get_index());
    const auto line_relocations = relocations_of(elf, rela_line, symbols);
    REQUIRE(line_relocations.size() == 4);
    for (size_t it = 0; it < line_relocations.size(); ++it)
      CHECK(line_relocations[it] == Rela{line_relocations[it].offset, it % 2 == 0 ? ".text" : ".data", abs16, 0});
    const auto *line_section = elf.sections[asmb::debugLineSection];
    const auto line_bytes = bits::span<const u8>(reinterpret_cast<const u8 *>(line_section->get_data()),
                                                 static_cast<size_t>(line_section->get_size()));
    const auto source_unit = parse_line_program_unit<ElfEndian::be>(line_bytes, 0);
    REQUIRE(source_unit.has_value());
    // One range per section, each a DW_RLE_start_length after the 12-byte table header.
    CHECK(relocations_of(elf, ".rela.debug_rnglists", symbols) ==
          std::vector<Rela>{{13, ".text", abs16, 0}, {17, ".data", abs16, 0}});
    // The source unit's abbreviation offset, DW_AT_stmt_list, DW_AT_ranges, and DW_AT_macros, then the addresses of
    // main, mid, loop, and x. The listing unit follows with only an abbreviation offset and DW_AT_stmt_list.
    const auto *info_section = elf.sections[asmb::debugInfoSection];
    const auto *abbrev_section = elf.sections[asmb::debugAbbrevSection];
    const auto info_bytes = bits::span<const u8>(reinterpret_cast<const u8 *>(info_section->get_data()),
                                                 static_cast<size_t>(info_section->get_size()));
    const auto abbrev_bytes = bits::span<const u8>(reinterpret_cast<const u8 *>(abbrev_section->get_data()),
                                                   static_cast<size_t>(abbrev_section->get_size()));
    const CompileUnitReader<ElfEndian::be> units(info_bytes, abbrev_bytes);
    const auto listing_unit = std::next(units.begin()).offset();
    using Addend = decltype(Rela::addend);
    auto info_relocations = relocations_of(elf, ".rela.debug_info", symbols);
    REQUIRE(info_relocations.size() == 10);
    // Zero the offsets of the symbol relocations, which depend on the lengths of earlier names.
    for (size_t it = 4; it < 8; ++it) info_relocations[it].offset = 0;
    CHECK(info_relocations ==
          std::vector<Rela>{
              {8, asmb::debugAbbrevSection, abs32, 0},
              {13, asmb::debugLineSection, abs32, 0},
              {17, asmb::debugRnglistsSection, abs32, sizeof(PackedRangeListHeader<ElfEndian::be>)},
              {21, asmb::debugMacroSection, abs32, 0},
              {0, ".text", abs16, 0},
              {0, ".text", abs16, 3},
              {0, ".text", abs16, 3},
              {0, ".data", abs16, 2},
              {listing_unit + 8, asmb::debugAbbrevSection, abs32, 0},
              {listing_unit + 13, asmb::debugLineSection, abs32, static_cast<Addend>(source_unit->next_unit)}});
    // The macro unit's debug_line_offset follows its version and flags.
    CHECK(relocations_of(elf, ".rela.debug_macro", symbols) ==
          std::vector<Rela>{{3, asmb::debugLineSection, abs32, 0}});

    // Ensure that the listing rows are assigned section-relative offsets.
    const auto input = to_input_elf(*result.elf());
    const auto tables = std::visit([](const auto &file) { return read_line_tables(*file); }, input);
    REQUIRE(tables.has_value());
    const auto &listing_name = result.listings.at(asmb::ListingKind::Assembler).file;
    REQUIRE(tables->count(listing_name) == 1);
    const auto rows = tables->find(listing_name)->second.rows();
    CHECK(std::vector<LineRow>(rows.begin(), rows.end()) == std::vector<LineRow>{{2, text, 0, 3},
                                                                                 {3, text, 3, 3},
                                                                                 {4, text, 3, 6},
                                                                                 {5, text, 6, 9},
                                                                                 {7, data_section, 0, 2},
                                                                                 {8, data_section, 2, 4}});
    REQUIRE(tables->count(asmb::debugLineSourceFile) == 1);
    const auto words = tables->find(asmb::debugLineSourceFile)->second.find_line(8);
    REQUIRE(!words.empty());
    CHECK((*words.begin()).section == data_section);
    CHECK((*words.begin()).start == 2);
  }
  SECTION("Pep/10 from streamed lines") {
    auto context = std::make_unique<asmb::Context>();
    asmb::Streamer<asmb_pep::Instruction> streamer{*context};
    context->symbol_table().define("long_function_name");
    backend::append_label(streamer, pep10_data_layout(), "long_function_name", tac::Linkage::External);
    const auto row = [](std::string_view name) { return pep::row_of(pep::pep10::instructions, name); };
    streamer.append_instruction({.row = row("ASLA"), .mode = pep::AddrMode::Unary});
    const auto callee = backend::symbol_reference(*context, pep10_data_layout(), "callee", 0);
    streamer.append_instruction({.row = row("CALL"), .mode = pep::AddrMode::I, .operand = callee});
    streamer.append_instruction({.row = row("RET"), .mode = pep::AddrMode::Unary});

    auto built = assemble_pep10({}, {.source = true}, std::move(context));
    auto parsed = assemble_pep10({}, {.source = true}, R"(.EXPORT long_function_name
long_function_name:
ASLA
CALL callee,i
RET
)");
    REQUIRE(built.ok());
    REQUIRE(parsed.ok());
    CHECK(built.formatted_source == parsed.formatted_source);
    auto built_elf = read_back(*built.elf()), parsed_elf = read_back(*parsed.elf());
    CHECK(std::ranges::equal(bytes_of(built_elf, ".text"), bytes_of(parsed_elf, ".text")));
    const auto built_symbols = symbols_of(built_elf), parsed_symbols = symbols_of(parsed_elf);
    CHECK(built_symbols == parsed_symbols);
    CHECK(relocations_of(built_elf, ".rela.text", built_symbols) ==
          relocations_of(parsed_elf, ".rela.text", parsed_symbols));
  }
  // RISC-V shares the writer. Validate that the output type is respected.
  SECTION("RISC-V") {
    auto rv = assemble_riscv(RISCVDriverOptions{}, {}, R"(.SECTION ".text", "rx"
addi x0, x0, 0
.SECTION ".data", "rw"
y: .word 1
)");
    REQUIRE(rv.ok());
    auto rv_elf = read_back(*rv.elf());
    CHECK(rv_elf.get_type() == bits::to_underlying(rel));
    CHECK(rv_elf.segments.size() == 0);
    CHECK(rv_elf.sections[".data"]->get_address() == 0);
  }
  // Absolute placement cannot be expressed in an ET_REL yet.
  SECTION("Allow .ORG and .BURN") {
    // .ORG pads its section with zeros up to an offset.
    auto org = assemble_pep10(Pep10DriverOptions{}, {}, ".ORG 0x0004\nLDWA 1,i\n");
    REQUIRE(org.ok());
    auto org_elf = read_back(*org.elf());
    const auto *org_text = org_elf.sections[".text"];
    REQUIRE(org_text != nullptr);
    REQUIRE(org_text->get_size() == 7);
    CHECK(std::vector<u8>(org_text->get_data(), org_text->get_data() + 4) == std::vector<u8>{0, 0, 0, 0});
    CHECK(static_cast<u8>(org_text->get_data()[4]) == 0xC0);
    // A linker script reads the burn address from the absolute .BURN symbol.
    auto burned = assemble_pep9(Pep9DriverOptions{}, {}, "LDWA 1,i\n.BURN 0xFFFF\nRET\n");
    REQUIRE(burned.ok());
    auto burned_elf = read_back(*burned.elf());
    const auto burned_symbols = symbols_of(burned_elf);
    const auto &burn = symbol_named(burned_symbols, ".BURN");
    CHECK(burn.shndx == ELFIO::SHN_ABS);
    CHECK(burn.bind == ELFIO::STB_GLOBAL);
    CHECK(burn.value == 0xFFFF);
    auto rv_org = assemble_riscv(RISCVDriverOptions{}, {}, ".ORG 0x8\naddi x0, x0, 0\n");
    REQUIRE(rv_org.ok());
    auto rv_org_elf = read_back(*rv_org.elf());
    REQUIRE(rv_org_elf.sections[".text"] != nullptr);
    CHECK(rv_org_elf.sections[".text"]->get_size() == 12);
  }
}
