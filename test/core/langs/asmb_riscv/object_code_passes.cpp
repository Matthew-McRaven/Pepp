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
#include <map>
#include <memory>
#include <sstream>
#include <tuple>
#include <vector>
#include "asmb_parser.hpp"
#include "assemble.hpp"
#include "core/arch/riscv/asmb/rvi_patterns.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/line/empty.hpp"
#include "core/compile/ir_machine/line/symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/driver/executable.hpp"
#include "core/formats/dwarf/symbols.hpp"
#include "core/formats/elf/riscv_attributes.hpp"
#include "core/langs/asmb/debug_line.hpp"
#include "core/langs/asmb/debug_macro.hpp"
#include "core/langs/asmb/listing.hpp"
#include "core/langs/asmb/macros.hpp"
#include "core/langs/asmb/object_code_error.hpp"
#include "core/langs/asmb_riscv/object_code.hpp"
#include "core/langs/asmb_riscv/parser.hpp"
#include "core/langs/asmb_riscv/text_format.hpp"
#include "core/math/bitmanip/span.hpp"
#include "elfio/elfio.hpp"

namespace {
using asmb_test::assemble;
using asmb_test::bytes_of;
using asmb_test::data;

struct SymbolFields {
  u64 value = 0, size = 0;
  pepp::bts::SymbolType type = pepp::bts::SymbolType::STT_NOTYPE;
  u16 section = 0;
  bool operator==(const SymbolFields &) const = default;
};
// Maps the name of each named symbol to its fields.
std::map<std::string, SymbolFields> symbols_of(pepp::tc::DriverResult &result) {
  std::map<std::string, SymbolFields> ret;
  std::visit(
      [&]<pepp::bts::ElfBits B, pepp::bts::ElfEndian E>(
          const std::unique_ptr<pepp::bts::PackedGrowableElfFile<B, E>> &elf) {
        const pepp::bts::PackedSymbolReader<B, E> symbols(*elf, pepp::bts::find_named_section(*elf, ".symtab"));
        for (const auto &symbol : symbols)
          if (const auto name = bits::until_nul(symbols.get_symbol_name(symbol)); !name.empty())
            ret.emplace(name, SymbolFields{symbol.st_value, symbol.st_size, symbol.st_type(), symbol.st_shndx});
      },
      result.elf()->elf);
  return ret;
}
} // namespace

TEST_CASE("RISCV ASM object code", "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:rv]") {
  using Parser = pepp::tc::asmb_riscv::Parser;
  using namespace pepp::tc;
  pepp::tc::asmb::Context ctx;
  SECTION("R Type: add x1, x2, x3") { // matches sources of samples add.S
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("add x1, x2, x3"));
    auto results = p.parse(diag);
    CHECK(diag.count() == 0);
    auto result = pepp::tc::asmb_riscv::split_to_sections(diag, results);
    CHECK(diag.count() == 0);
    auto &sections = result.sections;
    auto addresses = pepp::tc::asmb_riscv::assign_addresses(diag, sections, ctx.symbol_table());
    CHECK(addresses.container.size() == 1);
    auto instr = dynamic_cast<asmb_riscv::IntegerInstruction *>(sections[0].lines[0]);
    CHECK(instr != nullptr);
    CHECK(instr->mnemonic == riscv::ADD);
    CHECK(addresses.count(instr) == 1);
    CHECK(addresses.at(&*instr).address == 0);
    CHECK(addresses.at(&*instr).size == 4);
    auto object_code = pepp::tc::asmb_riscv::to_object_code(diag, addresses, sections, ctx.symbol_table());
    auto elf_result = pepp::tc::asmb_riscv::to_elf(sections, addresses, object_code, ctx.symbol_table());
    // Read what would actually be written, rather than the in-memory model of it.
    const auto bytes = pepp::tc::asmb::elf_bytes(elf_result);
    std::istringstream in(std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
    ELFIO::elfio elf;
    REQUIRE(elf.load(in));
    REQUIRE(elf.sections[".text"] != nullptr);
    CHECK(elf.sections[".text"]->get_size() == 4);
    CHECK(elf.sections[".text"]->get_flags() == (ELFIO::SHF_ALLOC | ELFIO::SHF_EXECINSTR));
    CHECK(elf.sections[".text"]->get_addr_align() == 4);
    // Per samples directory, bytes should be little-endian b3 00 31 00
    auto text_section = elf.sections[".text"];
    auto data = text_section->get_data();
    CHECK((u8)data[0] == 0xb3);
    CHECK((u8)data[1] == 0x00);
    CHECK((u8)data[2] == 0x31);
    CHECK((u8)data[3] == 0x00);
  }
  SECTION("DWARF 5 .debug_line output") {
    pepp::tc::DiagnosticTable diag;
    auto p = Parser(ctx, data("add x1, x2, x3\nsub x1, x2, x3"));
    auto results = p.parse(diag);
    auto result = pepp::tc::asmb_riscv::split_to_sections(diag, results);
    auto &sections = result.sections;
    auto addresses = pepp::tc::asmb_riscv::assign_addresses(diag, sections, ctx.symbol_table());
    auto object_code = pepp::tc::asmb_riscv::to_object_code(diag, addresses, sections, ctx.symbol_table());
    const pepp::tc::asmb::DebugLineFiles files{.source = "prog.s", .directory = "/work"};
    const auto no_text = [](const pepp::tc::MachineIR &) { return std::string(); };
    const auto layout =
        pepp::tc::asmb::layout_listing(pepp::tc::asmb::ListingKind::Assembler, pepp::tc::asmb_riscv::listing_style,
                                       "listing", results, addresses, no_text);
    const auto listings = bits::span<const pepp::tc::asmb::Listing>(&layout, 1);
    auto elf_result =
        pepp::tc::asmb_riscv::to_elf(sections, addresses, object_code, ctx.symbol_table(), files, {}, listings);
    REQUIRE(diag.count() == 0);
    const auto bytes = pepp::tc::asmb::elf_bytes(elf_result);
    std::istringstream in(std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
    ELFIO::elfio elf;
    REQUIRE(elf.load(in));
    const auto bytes_of = [&](const char *name) {
      const auto *sec = elf.sections[name];
      REQUIRE(sec != nullptr);
      return bits::span<const u8>(reinterpret_cast<const u8 *>(sec->get_data()), static_cast<size_t>(sec->get_size()));
    };
    const auto encoded = bytes_of(pepp::tc::asmb::debugLineSection);

    const auto source = pepp::bts::parse_line_program_unit<pepp::bts::ElfEndian::le>(encoded, 0);
    REQUIRE(source.has_value());
    CHECK(source->header.address_size == 4);
    CHECK(source->header.files[0].path == "prog.s");
    CHECK(source->header.directories == std::vector<std::string>{"/work"});
    std::vector<std::pair<u64, u64>> rows;
    for (const auto &row : pepp::bts::LineProgramReader<pepp::bts::ElfEndian::le>(*source)) {
      REQUIRE(row.has_value());
      rows.emplace_back(row->address, row->end_sequence ? 0 : row->line);
    }
    // The sequence ends after the second instruction.
    CHECK(rows == std::vector<std::pair<u64, u64>>{{0, 1}, {4, 2}, {8, 0}});

    // The listing unit follows the source unit in the same section.
    const auto listing = pepp::bts::parse_line_program_unit<pepp::bts::ElfEndian::le>(encoded, source->next_unit);
    REQUIRE(listing.has_value());
    CHECK(listing->header.files[0].path == "listing");
    CHECK(listing->next_unit == encoded.size());

    // The compilation unit is named after the source unit's file
    const auto *info = elf.sections[pepp::tc::asmb::debugInfoSection];
    REQUIRE(info != nullptr);
    const auto info_bytes = std::string_view(info->get_data(), info->get_size());
    CHECK(info_bytes.find("prog.s") != std::string_view::npos);
    CHECK(info_bytes.find("/work") != std::string_view::npos);

    const auto input = pepp::tc::asmb::to_input_elf(elf_result);
    const auto tables = std::visit([](const auto &file) { return pepp::bts::read_line_tables(*file); }, input);
    REQUIRE(tables.has_value());
    REQUIRE(tables->count("prog.s") == 1);
    const auto source_rows = tables->find("prog.s")->second.rows();
    REQUIRE(source_rows.size() == 2);
    CHECK(source_rows[0].line == 1);
    CHECK(source_rows[1].line == 2);
    // Each instruction's listing line follows the one before.
    REQUIRE(tables->count("listing") == 1);
    const auto &listing_table = tables->find("listing")->second;
    const auto *first = listing_table.find_address(source_rows[0].section, source_rows[0].start);
    const auto *second = listing_table.find_address(source_rows[1].section, source_rows[1].start);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    CHECK(second->line > first->line);
  }
}

namespace {
struct Expect {
  const char *name;
  u64 address, size;
  bool is_code;
};
} // namespace
TEST_CASE("RISCV ASM .debug_macro", "[scope:core][scope:core.langs][kind:unit][arch:rv]") {
  using namespace pepp::tc;
  const auto source = ".macro inc reg\naddi \\reg, \\reg, 1\n.endm\ninc x5\n";
  ExecutableSpec spec;
  spec.sources.push_back(AssemblySource{"macros.s", RISCVDriverOptions{}, {}, source});
  auto result = assemble_and_link(std::move(spec));
  REQUIRE(result.ok());
  const auto input = result.open();
  const auto macros = std::visit([](const auto &file) { return asmb::read_macros(*file); }, input);
  REQUIRE(macros.has_value());
  // Pseudo-instructions are macros in the table, so only inc is exported.
  REQUIRE(macros->size() == 1);
  CHECK((*macros)[0].definition->name == "inc");
  CHECK((*macros)[0].line == 1);
}

TEST_CASE("RISCV ASM object code symbol-only lines",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:rv]") {
  using namespace pepp::tc;
  // Sections run A B A, with labels at the tail of the first A and code after them in the second A.
  auto result = assemble<RISCVDriverOptions>(".SECTION \".text\", \"rwx\"\n"
                                             "add x1, x2, x3\n"      // 0x0
                                             "a:\nb:\n# comment\n\n" // a, b: target the sub, across comments and blanks
                                             "sub x1, x2, x3\n"      // 0x4
                                             "c:\n"                  // labels the line of d
                                             "d: add x1, x2, x3\n"   // 0x8
                                             "f:\ng:\n"              // Points to the trailing sub in re-opened section
                                             ".SECTION \".data\", \"rw\"\n"
                                             "e:\n"      // target is data, not code
                                             ".WORD 5\n" // 0x0, since each section starts at 0
                                             "h:\n"      // tail of B
                                             ".SECTION \".text\", \"rwx\"\n"
                                             "sub x1, x2, x3\n"); // 0xc, after the tail labels
  REQUIRE(result.diagnostics.count() == 0);
  std::map<std::string, pepp::core::symbol::Entry *> symbols;
  for (const auto &line : result.context->lines())
    if (auto sym = line->typed_attribute<SymbolDeclaration>(); sym) symbols[std::string(sym->entry->name)] = sym->entry;
  const std::vector<Expect> expected{{"a", 0x4, 4, true},  {"b", 0x4, 4, true}, {"c", 0x8, 4, true},
                                     {"d", 0x8, 4, true},  {"f", 0xc, 4, true}, {"g", 0xc, 4, true},
                                     {"e", 0x0, 4, false}, {"h", 0x4, 0, false}};
  REQUIRE(symbols.size() == expected.size());
  for (const auto &e : expected) {
    CAPTURE(e.name);
    REQUIRE(symbols.count(e.name) == 1);
    const auto *location = location_of(*symbols.at(e.name));
    REQUIRE(location);
    CHECK(location->address == e.address);
    CHECK(location->size == e.size);
    CHECK(location->is_code == e.is_code);
  }
  // Labels share a location but remain distinct symbols.
  CHECK(symbols.at("a") != symbols.at("b"));
  // Symbol-only lines occupy no space.
  CHECK(bytes_of(result, ".text").size() == 16);
  CHECK(bytes_of(result, ".data").size() == 4);
}

TEST_CASE("RISCV ASM section alignment", "[scope:core][scope:core.langs][kind:unit][arch:rv]") {
  using namespace pepp::tc;
  auto result = assemble<RISCVDriverOptions>("nop\n.p2align 4\nnop\n.data\n.balign 0\n.byte 1\n.balign 8\n.byte 2\n");
  std::vector<u8> nops;
  for (int it = 0; it < 5; it++) nops.insert(nops.end(), {0x13, 0, 0, 0});
  CHECK(bytes_of(result, ".text") == nops);
  CHECK(bytes_of(result, ".data") == std::vector<u8>{1, 0, 0, 0, 0, 0, 0, 0, 2});
  std::visit(
      [](const auto &elf) {
        const auto alignment = [&](const char *name) -> u64 {
          return elf->section_headers[pepp::bts::find_named_section(*elf, name)].sh_addralign;
        };
        CHECK(alignment(".text") == 16);
        CHECK(alignment(".data") == 8);
      },
      result.elf()->elf);
}

TEST_CASE("RISCV ASM section flags", "[scope:core][scope:core.langs][kind:unit][arch:rv]") {
  using namespace pepp::tc;
  using enum asmb::ObjectCodeError;
  // Changing the flags of a special section only warns.
  auto result = assemble<RISCVDriverOptions>("nop\n.section .text, \"awx\"\nnop\n.section .comment\n.byte 1\n"
                                             ".section .rodata1\n.byte 1\n.section .data1\n.byte 1\n");
  REQUIRE(asmb_test::diagnostics_in(result.diagnostics) ==
          std::vector<std::string>{"2: " + to_string(Section_FlagsChanged, ".text")});
  CHECK(result.diagnostics.count(Severity::Error) == 0);
  std::visit(
      [](const auto &elf) {
        using enum pepp::bts::SectionFlags;
        const auto flags = [&](const char *name) -> u64 {
          return elf->section_headers[pepp::bts::find_named_section(*elf, name)].sh_flags;
        };
        CHECK(flags(".text") == (bits::to_underlying(SHF_ALLOC) | bits::to_underlying(SHF_EXECINSTR)));
        CHECK(flags(".comment") == 0);
        CHECK(flags(".rodata1") == bits::to_underlying(SHF_ALLOC));
        CHECK(flags(".data1") == (bits::to_underlying(SHF_ALLOC) | bits::to_underlying(SHF_WRITE)));
      },
      result.elf()->elf);
  const auto changed = assemble<RISCVDriverOptions>(".section .a, \"a\"\n.word 1\n.section .a, \"aw\"\n");
  CHECK(changed.diagnostics.count(Severity::Fatal) == 1);
}

TEST_CASE("RISCV ASM idents", "[scope:core][scope:core.langs][kind:unit][arch:rv]") {
  auto result = assemble<pepp::tc::RISCVDriverOptions>("nop\n.ident \"a\"\n.ident \"b\"\nnop\n");
  REQUIRE(result.ok());
  CHECK(bytes_of(result, ".comment") == std::vector<u8>{0, 'a', 0, 'b', 0});
  CHECK(bytes_of(result, ".text").size() == 8);
}

TEST_CASE("RISCV ASM aliases", "[scope:core][scope:core.langs][kind:unit][arch:rv]") {
  using namespace pepp::tc;
  using enum pepp::bts::SymbolType;
  // The chain of aliases crosses sections and precedes its target.
  auto result = assemble<RISCVDriverOptions>("nop\n.set a, b + 4\n.set b, f + 4\n.set here, . + 8\nnop\n.data\n"
                                             ".type f, @function\n.word 0\nf:\ng: .word 0\n.size f, 4\n"
                                             "large: .zero 0x10004\n");
  REQUIRE(result.ok());
  auto symbols = symbols_of(result);
  CHECK(symbols["f"] == SymbolFields{4, 4, STT_FUNC, symbols["f"].section});
  CHECK(symbols["a"] == SymbolFields{12, 4, STT_FUNC, symbols["f"].section});
  CHECK(symbols["here"].value == 12);
  CHECK(symbols["here"].type == STT_NOTYPE);
  CHECK(symbols["large"].size == 0x10004);
  CHECK(symbols["here"].section != symbols["f"].section);

  const auto invalid = assemble<RISCVDriverOptions>(".set a, b\n.word a\n.comm c, 8\n.set d, c + 4\n");
  using enum asmb::ObjectCodeError;
  CHECK(asmb_test::diagnostics_in(invalid.diagnostics) ==
        std::vector<std::string>{"1: " + to_string(Equate_UndefinedSymbol, "b"),
                                 "4: " + to_string(Equate_CommonSymbol, "c")});
}

TEST_CASE("RISCV ASM common symbols", "[scope:core][scope:core.langs][kind:unit][arch:rv]") {
  using namespace pepp::tc;
  using enum pepp::bts::SymbolType;
  using enum asmb::ObjectCodeError;
  // Only x is local, and it follows the other contents of .bss.
  auto result = assemble<RISCVDriverOptions>(".local x\n.comm x, 8, 4\n.comm y, 12, 4\nlw a0, %lo(y)(a0)\n"
                                             ".bss\n.zero 1\n");
  REQUIRE(result.ok());
  auto symbols = symbols_of(result);
  const auto section_of = [&](const char *name) -> u16 {
    return std::visit([&](const auto &elf) { return pepp::bts::find_named_section(*elf, name); }, result.elf()->elf);
  };
  CHECK(symbols["x"] == SymbolFields{4, 8, STT_OBJECT, section_of(".bss")});
  CHECK(symbols["y"] == SymbolFields{4, 12, STT_OBJECT, bits::to_underlying(pepp::bts::SectionIndices::SHN_COMMON)});

  const auto invalid = assemble<RISCVDriverOptions>("x: nop\n.comm x, 4\n.weak y\n.comm y, 4\n");
  CHECK(asmb_test::diagnostics_in(invalid.diagnostics) ==
        std::vector<std::string>{"1: " + to_string(Symbol_MultiplyDefined, "x"),
                                 "2: " + to_string(Symbol_MultiplyDefined, "x"),
                                 "4: " + to_string(Symbol_WeakCommon, "y")});

  // Use .bss, since the assembler allocates no bytes for a Z section.
  const auto too_large = assemble<RISCVDriverOptions>(".bss\n.zero 0xFFFFFFFF\n.zero 2\n");
  REQUIRE(too_large.diagnostics.count() == 1);
  CHECK(too_large.diagnostics.cbegin()->second.message == "object code must fit within 4294967295 bytes.");
}

TEST_CASE("RISCV ASM attributes", "[scope:core][scope:core.langs][kind:unit][arch:rv]") {
  using namespace pepp::bts;
  using namespace pepp::tc;
  using enum RISCVAttributeTag;
  using Attributes = std::map<u64, RISCVAttributeValue>;
  // A later value for a tag replaces an earlier one.
  const std::pair<std::string, Attributes> cases[] = {
      {"nop\n", {{bits::to_underlying(Arch), "rv32i2p1"}}},
      {".attribute arch, \"rv32i\"\n.attribute stack_align, 4\n.attribute 4, 16\n.attribute 41, \"text\"\n",
       {{bits::to_underlying(Arch), "rv32i2p1"}, {bits::to_underlying(StackAlign), u64{16}}, {41, "text"}}}};
  for (const auto &[source, expected] : cases) {
    CAPTURE(source);
    auto result = assemble<RISCVDriverOptions>(source);
    REQUIRE(result.ok());
    const auto attributes = read_riscv_attributes(bytes_of(result, ".riscv.attributes"));
    REQUIRE(attributes.has_value());
    CHECK(*attributes == expected);
  }
}

TEST_CASE("RISCV ASM symbol types", "[scope:core][scope:core.langs][kind:unit][arch:rv]") {
  using namespace pepp::tc;
  using enum pepp::bts::SymbolType;
  // Without .type, the first line after a label decides the label's type.
  auto result =
      assemble<RISCVDriverOptions>(".file \"a.c\"\n.type f, @function\nf: .word 0\n.type d, \"object\"\nd: nop\n"
                                   ".type n, STT_NOTYPE\nn: nop\ng: nop\n.type u, %function\n");
  REQUIRE(result.diagnostics.count() == 0);
  std::map<std::string, pepp::bts::SymbolType> types;
  for (const auto &[name, symbol] : symbols_of(result)) types.emplace(name, symbol.type);
  CHECK(
      types ==
      std::map<std::string, pepp::bts::SymbolType>{
          {"a.c", STT_FILE}, {"f", STT_FUNC}, {"d", STT_OBJECT}, {"n", STT_NOTYPE}, {"g", STT_FUNC}, {"u", STT_FUNC}});

  using enum pepp::bts::Tags;
  const auto input = pepp::bts::to_input_elf(result.elf()->elf);
  const auto units = std::visit([](const auto &elf) { return pepp::bts::read_symbols(*elf); }, input);
  REQUIRE(units.has_value());
  std::map<std::string_view, pepp::bts::Tags> tags;
  for (const auto &symbol : units->front().symbols) tags.emplace(symbol.name, symbol.tag);
  CHECK(tags == std::map<std::string_view, pepp::bts::Tags>{
                    {"f", DW_TAG_subprogram}, {"d", DW_TAG_variable}, {"n", DW_TAG_label}, {"g", DW_TAG_label}});
}

TEST_CASE("RISCV ASM object code relocations",
          "[scope:core][scope:core.langs][level:asmb3][level:asmb5][kind:unit][arch:rv]") {
  using Parser = pepp::tc::asmb_riscv::Parser;
  using namespace pepp::tc;
  using enum pepp::bts::RelocationsRISCV;
  struct Assembled {
    DiagnosticTable diag;
    // Keep the context alive after parsing: its arena owns the lines' attributes, and relocations point into its symbol
    // table. Heap-allocated because asmb::Context cannot move.
    std::unique_ptr<asmb::Context> context = std::make_unique<asmb::Context>();
    std::vector<MachineIR *> program;
    asmb_riscv::SectionAnalysisResults split;
    asmb::IRMemoryAddressTable<asmb_riscv::Address> addresses;
    asmb::ProgramObjectCodeResult code;
  };
  const auto assemble = [](const char *source) {
    Assembled ret;
    auto p = Parser(*ret.context, data(source));
    ret.program = asmb::flatten_macros(*ret.context, p.parse(ret.diag));
    REQUIRE(ret.diag.count() == 0);
    ret.split = asmb_riscv::split_to_sections(ret.diag, ret.program);
    ret.addresses = asmb_riscv::assign_addresses(ret.diag, ret.split.sections, ret.context->symbol_table());
    ret.code = asmb_riscv::to_object_code(ret.diag, ret.addresses, ret.split.sections, ret.context->symbol_table());
    return ret;
  };
  const auto word = [](const Assembled &assembled, u32 offset) {
    const auto bytes = assembled.code.section_slices.at(0).get(offset, 4);
    return u32(bytes[0]) | u32(bytes[1]) << 8 | u32(bytes[2]) << 16 | u32(bytes[3]) << 24;
  };
  // One use of each fixup rule. data is 0x1800 past the auipc, so its lower 12 bits (0x800) sign-extend negative.
  auto result = assemble(R"(k: .equ 5
beq x1, x2, .Lhi
jal x1, ext + 4
lui x1, %hi(data)
addi x1, x1, %lo(data + 8)
sw x1, %lo(data)(x2)
.Lhi: auipc x1, %pcrel_hi(data)
addi x1, x1, %pcrel_lo(.Lhi)
sw x1, %pcrel_lo(.Lhi+4)(x2)
.word ext + (1 == 1)
lui x1, %hi(k)
.Lunused: nop
.skip 0x17E8
data: .word 0)");
  REQUIRE(result.diag.count() == 0);
  SECTION("instruction types+operand patterns that we can relocate") {
    struct Expected {
      u32 offset;
      pepp::bts::RelocationsRISCV type;
      std::string symbol;
      i64 addend;
    };
    // A constant (k) generates no relocations
    const std::vector<Expected> expected{
        {0, R_RISCV_BRANCH, ".Lhi", 0},
        {4, R_RISCV_JAL, "ext", 4},
        {8, R_RISCV_HI20, "data", 0},
        {12, R_RISCV_LO12_I, "data", 8},
        {16, R_RISCV_LO12_S, "data", 0},
        {20, R_RISCV_PCREL_HI20, "data", 0},
        {24, R_RISCV_PCREL_LO12_I, ".Lhi", 0},
        {28, R_RISCV_PCREL_LO12_S, ".Lhi", 4},
        // (1 == 1) adds -1.
        {32, R_RISCV_32, "ext", -1},
    };
    const auto &relocations = result.code.relocations.at(0);
    REQUIRE(relocations.size() == expected.size());
    for (std::size_t it = 0; it < expected.size(); it++) {
      CAPTURE(it);
      CHECK(relocations[it].section_offset == expected[it].offset);
      CHECK(relocations[it].type == bits::to_underlying(expected[it].type));
      CHECK(relocations[it].target.symbol->name == expected[it].symbol);
      CHECK(relocations[it].target.addend == expected[it].addend);
    }
  }
  SECTION("Same-section PC-relative fixups have gas's value S + A - P") {
    CHECK((word(result, 0) >> 25 == 0 && ((word(result, 0) >> 7) & 0x1F) == 20));     // B-type, .Lhi is 20 ahead
    CHECK(word(result, 20) >> 12 == 2);                                               // U-type imm
    CHECK(word(result, 24) >> 20 == 0x800);                                           // I-type imm[11:0]
    CHECK((word(result, 28) >> 25 == 0x40 && ((word(result, 28) >> 7) & 0x1F) == 4)); // S-type imm[11:5], imm[4:0]
  }
  SECTION("Local labels are removed unless they are a target of a relocation") {
    auto written =
        asmb_riscv::to_elf(result.split.sections, result.addresses, result.code, result.context->symbol_table());
    const auto bytes = elf_bytes(written);
    std::istringstream in(std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
    ELFIO::elfio elf;
    REQUIRE(elf.load(in));
    const ELFIO::symbol_section_accessor symbols(elf, elf.sections[".symtab"]);
    const auto name_of = [&](ELFIO::Elf_Xword index) {
      std::string name;
      ELFIO::Elf64_Addr value;
      ELFIO::Elf_Xword size;
      unsigned char bind, type, other;
      ELFIO::Elf_Half shndx;
      symbols.get_symbol(index, name, value, size, bind, type, shndx, other);
      return name;
    };
    std::vector<std::string> names;
    for (ELFIO::Elf_Xword it = 0; it < symbols.get_symbols_num(); it++) names.push_back(name_of(it));
    CHECK(std::ranges::contains(names, ".Lhi"));
    CHECK(!std::ranges::contains(names, ".Lunused"));
    CHECK(std::ranges::contains(names, "data"));
    // The %pcrel_lo references .Lhi rather than its section+offset.
    const ELFIO::relocation_section_accessor relocations(elf, elf.sections[".rela.text"]);
    ELFIO::Elf64_Addr offset;
    ELFIO::Elf_Word symbol;
    unsigned type;
    ELFIO::Elf_Sxword addend;
    REQUIRE(relocations.get_entry(6, offset, symbol, type, addend));
    CHECK((offset == 24 && type == bits::to_underlying(R_RISCV_PCREL_LO12_I)));
    CHECK((name_of(symbol) == ".Lhi" && addend == 0));
  }
  SECTION("Symbol differences") {
    // Labels in one section still need relocations as. Eventual linker relaxation can move them.
    const char *source = R"(.La: nop
b: nop
.word b - .La
.word d - b + 8
.word ext - .
.word b + 4 - .
.half ext - .La
.byte d - ext
.byte b - .La
.data
d: .word 0)";
    auto object = assemble(source);
    REQUIRE(object.diag.count() == 0);
    const std::vector<std::tuple<u32, pepp::bts::RelocationsRISCV, std::string, i64>> expected{
        {8, R_RISCV_ADD32, "b", 0},    {8, R_RISCV_SUB32, ".La", 0},     {12, R_RISCV_ADD32, "d", 8},
        {12, R_RISCV_SUB32, "b", 0},   {16, R_RISCV_32_PCREL, "ext", 0}, {20, R_RISCV_32_PCREL, "b", 4},
        {24, R_RISCV_ADD16, "ext", 0}, {24, R_RISCV_SUB16, ".La", 0},    {26, R_RISCV_ADD8, "d", 0},
        {26, R_RISCV_SUB8, "ext", 0},  {27, R_RISCV_ADD8, "b", 0},       {27, R_RISCV_SUB8, ".La", 0},
    };
    const auto &relocations = object.code.relocations.at(0);
    REQUIRE(relocations.size() == expected.size());
    for (std::size_t it = 0; it < expected.size(); it++) {
      CAPTURE(it);
      const auto &[offset, type, symbol, addend] = expected[it];
      CHECK(relocations[it].section_offset == offset);
      CHECK(relocations[it].type == bits::to_underlying(type));
      CHECK(relocations[it].target.symbol->name == symbol);
      CHECK(relocations[it].target.addend == addend);
    }
    // In an ET_REL, ADD and SUB add to the current value of field. 0-init by default.
    // A defined R_RISCV_32_PCREL holds b + 4 - 20.
    std::vector<u8> fields(20, 0);
    fields[12] = 0xF4, fields[13] = fields[14] = fields[15] = 0xFF;
    CHECK(std::ranges::equal(object.code.section_slices.at(0).get(8, 20), fields));
    // GNU ld adds the addend of an R_RISCV_SUB32, so the relocation keeps its label.
    auto elf = asmb_riscv::to_elf(object.split.sections, object.addresses, object.code, object.context->symbol_table());
    const auto bytes = elf_bytes(elf);
    CHECK(!std::ranges::search(bytes, std::string_view(".La")).empty());
  }
  SECTION("Far branches") {
    // A target in another section or undefined is at an unknown distance, so the branch becomes the inverted branch
    // over a jal, as in gas. Fields whose distance is unknown hold 0.
    const auto object =
        assemble("beq x1, x2, n\njal x1, n\nn: nop\nbeq x1, x2, d\nblt x3, x4, ext\n.data\nd: .word 0");
    REQUIRE(object.diag.count() == 0);
    const auto numeric = assemble("beq x1, x2, 8\njal x1, 4\nnop\nbne x1, x2, 8\nj 0\nbge x3, x4, 8\nj 0");
    REQUIRE(numeric.diag.count() == 0);
    for (u32 offset = 0; offset < 28; offset += 4) {
      CAPTURE(offset);
      CHECK(word(object, offset) == word(numeric, offset));
    }
    const std::vector<std::tuple<u32, pepp::bts::RelocationsRISCV, std::string>> expected{
        {0, R_RISCV_BRANCH, "n"}, {4, R_RISCV_JAL, "n"}, {16, R_RISCV_JAL, "d"}, {24, R_RISCV_JAL, "ext"}};
    const auto &relocations = object.code.relocations.at(0);
    REQUIRE(relocations.size() == expected.size());
    for (std::size_t it = 0; it < expected.size(); it++) {
      CAPTURE(it);
      const auto &[offset, type, symbol] = expected[it];
      CHECK(relocations[it].section_offset == offset);
      CHECK(relocations[it].type == bits::to_underlying(type));
      CHECK(relocations[it].target.symbol->name == symbol);
    }
  }
  SECTION("Branches to a weak symbol") {
    // The linker may override n with a definition out of range.
    const auto object = assemble(".weak n\nbeq x1, x2, n\nn: nop");
    REQUIRE(object.diag.count() == 0);
    const auto &relocations = object.code.relocations.at(0);
    REQUIRE(relocations.size() == 1);
    CHECK((relocations[0].section_offset == 4 && relocations[0].type == bits::to_underlying(R_RISCV_JAL)));
  }
  SECTION("Branches beyond 4 KiB in one section") {
    // The branch to m is in range until the branch after it becomes far. A branch reaches 4096 bytes back.
    const auto object = assemble("beq x1, x2, m\nbeq x1, x2, n\n.skip 4084\nm: nop\nq: .skip 4096\n"
                                 "n: beq x1, x2, q\nbeq x1, x2, q\n");
    REQUIRE(object.diag.count() == 0);
    const auto numeric = assemble("bne x1, x2, 8\nj 4096\nbeq x1, x2, -4096\nj -4104");
    REQUIRE(numeric.diag.count() == 0);
    CHECK((word(object, 0) == word(numeric, 0) && word(object, 4) == word(numeric, 4)));
    CHECK((word(object, 8200) == word(numeric, 8) && word(object, 8208) == word(numeric, 12)));
    std::vector<std::pair<u32, u32>> offsets;
    for (const auto &relocation : object.code.relocations.at(0))
      offsets.emplace_back(relocation.section_offset, relocation.type);
    const auto jal = bits::to_underlying(R_RISCV_JAL), branch = bits::to_underlying(R_RISCV_BRANCH);
    CHECK(offsets == std::vector<std::pair<u32, u32>>{{4, jal}, {12, jal}, {8200, branch}, {8208, jal}});
  }
  SECTION("Load immediate") {
    const auto load = assemble("li x1, 0xFFFFFFFF"), add = assemble("addi x1, x0, -1");
    const auto compare = assemble(".if (1 == 1) == -1\nli x1, 1 == 1\n.endif");
    REQUIRE((load.diag.count() == 0 && add.diag.count() == 0 && compare.diag.count() == 0));
    CHECK((load.code.section_slices.at(0).size() == 4 && word(load, 0) == word(add, 0)));
    CHECK((compare.code.section_slices.at(0).size() == 4 && word(compare, 0) == word(add, 0)));
  }
  SECTION("Calls in an object file") {
    // The R_RISCV_CALL_PLT covers both the auipc and the jalr.
    const auto object = assemble("tail f\nf: nop");
    REQUIRE(object.diag.count() == 0);
    const auto &relocations = object.code.relocations.at(0);
    REQUIRE(relocations.size() == 1);
    CHECK((relocations[0].type == bits::to_underlying(R_RISCV_CALL_PLT) && relocations[0].target.symbol->name == "f"));
    CHECK((word(object, 0) >> 12 == 0 && word(object, 4) >> 20 == 0));
  }
  SECTION("Invalid relocations") {
    using E = asmb::ObjectCodeError;
    using enum E;
    // The accepted forms of each are covered above.
    for (const auto &[source, error] : std::vector<std::pair<const char *, E>>{
             {"addi x1, x1, %hi(l)\nl:", Argument_NotRelocatable},                  // Wrong instruction type for %hi
             {".word l * 2\nl:", Argument_NotRelocatable},                          // Not symbol [+ constant]
             {"addi x1, x1, d - l\nl: nop\n.data\nd:", Argument_NotRelocatable},    // Only data has ADD/SUB
             {"addi x1, x1, %pcrel_lo(l)\nl: nop", Argument_UnpairedPcrelLo},       // Not an auipc
             {"l: lui x1, 1\naddi x1, x1, %pcrel_lo(l)", Argument_UnpairedPcrelLo}, // No %pcrel_hi
             {"l: auipc x1, %call_plt(f)\naddi x1, x1, %pcrel_lo(l)\nf:", Argument_UnpairedPcrelLo}, // Not %pcrel_hi
             // The label has the offset of the auipc, but in another section.
             {"auipc x1, %pcrel_hi(l)\naddi x1, x1, %pcrel_lo(l)\n.data\nl: .word 0", Argument_UnpairedPcrelLo},
         }) {
      CAPTURE(source);
      const auto rejected = assemble(source);
      REQUIRE(rejected.diag.count() == 1);
      CHECK(rejected.diag.cbegin()->second.message == to_string(error));
    }
  }
}
