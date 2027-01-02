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
#include "core/link/output_file.hpp"
#include <array>
#include <catch.hpp>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
#include "./helpers.hpp"
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/driver/asmb_driver.hpp"
#include "core/driver/executable.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/link/diagnostics_describe.hpp"
#include "core/link/linker_passes.hpp"

#if (defined(__unix__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
using namespace link_test;

// Link two objects with a script, which has both a gap between members and padding after the last one. The first
// object's .text is relocated against symbol. The second object defines value in .data, none in an empty section, dead
// in a discarded one, and "in", a tail of main, in .text.
LinkContext link(std::optional<std::string> entry, RelocationsPep type = RelocationsPep::R_PEP10_ABS16,
                 std::string_view symbol = "value") {
  using enum SectionFlags;
  using enum SectionTypes;
  using namespace bits;
  pepp::tc::DiagnosticTable diag;
  auto script = pepp::tc::ldscript::parse(diag, R"(ENTRY(main)
SECTIONS {
  .text 0x100 : { *(.text) . = ALIGN(8); }
  .data : { *(.data) }
  .none : { *(.none) }
  .bss : { *(.bss) }
  /DISCARD/ : { *(.gone) }
})");
  REQUIRE(diag.count() == 0);
  LinkOptions options;
  options.entry = std::move(entry);
  options.inputs.push_back({LinkInput::Script{std::move(script)}});
  options.inputs.push_back({object_with({{".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, 0, 1, {1, 2, 3}},
                                         {".bss", SHT_NOBITS, SHF_ALLOC | SHF_WRITE, 4}},
                                        {{"main", 2, 1}, {"value"}, {"none"}, {"dead"}}, {{2, 1, type, symbol, 2}})});
  options.inputs.push_back({object_with({{".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, 0, 4, {4, 5}},
                                         {".data", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, 0, 1, {6}},
                                         {".none", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE},
                                         {".gone", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, 0, 1, {9}}},
                                        {{"value", 3, 0}, {"none", 4, 0}, {"dead", 5, 0}, {"in", 2, 1}})});
  return do_link(std::move(options));
}

// Returns the entry point of a link's output.
u32 entry_point(const LinkContext &context) { return reread<ElfBits::b32, ElfEndian::le>(context).header.e_entry; }

// Returns the value of each symbol that has a name and is not a section symbol.
template <ElfBits B, ElfEndian E> std::map<std::string, u64> symbol_values(const PackedInputElfFile<B, E> &elf) {
  std::map<std::string, u64> ret;
  const auto index = find_named_section(elf, ".symtab");
  REQUIRE(index != 0);
  const PackedSymbolReader<B, E> symtab(elf, index);
  for (const auto symbol : symtab | std::views::drop(1)) {
    const auto name = symtab.get_symbol_name(symbol);
    if (symbol.st_type() != SymbolType::STT_SECTION && !name.empty())
      ret[std::string(name.data(), name.size())] = symbol.st_value;
  }
  return ret;
}
} // namespace

TEST_CASE("Executable linker outputs", "[scope:core][scope:core.link][kind:int][arch:*]") {
  using enum SectionFlags;
  using enum SectionTypes;
  using enum SegmentFlags;
  using enum SymbolType;
  using namespace bits;
  using Section = std::tuple<std::string_view, u32, u32, u32, u32>;
  using Segment = std::tuple<u32, u32, u32, u32>;
  using Symbol = std::tuple<std::string_view, SymbolType, u16, u32>;
  auto result = link(std::nullopt);
  CHECK(result.diagnostics.size() == 0);
  const auto elf = reread<ElfBits::b32, ElfEndian::le>(result);

  CHECK(elf.header.e_type == to_underlying(ElfFileType::ET_EXEC));
  CHECK(elf.header.e_machine == to_underlying(ElfMachineType::EM_PEP10));
  // main is 1 byte into the first object's .text.
  CHECK(elf.header.e_entry == 0x101);

  // The empty .none is discarded. The output sections come before .strtab and .symtab.
  std::vector<Section> sections;
  for (u16 index = 2; index < 5; ++index) {
    const auto &header = elf.section_headers[index];
    sections.emplace_back(section_name(elf, index), header.sh_type, header.sh_flags, header.sh_addr, header.sh_size);
  }
  CHECK(sections == std::vector<Section>{
                        {".text", to_underlying(SHT_PROGBITS), to_underlying(SHF_ALLOC | SHF_EXECINSTR), 0x100, 8},
                        {".data", to_underlying(SHT_PROGBITS), to_underlying(SHF_ALLOC | SHF_WRITE), 0x108, 1},
                        {".bss", to_underlying(SHT_NOBITS), to_underlying(SHF_ALLOC | SHF_WRITE), 0x109, 4},
                    });
  CHECK(elf.section_headers[2].sh_addralign == 4);
  // The second member is aligned to 4, and ALIGN(8) pads the end of the section. The relocation wrote value + 2,
  // which is 0x10a, over bytes 1 and 2 in the file's byte order.
  const auto text = section_bytes(elf, 2);
  CHECK(std::vector<u8>(text.begin(), text.end()) == std::vector<u8>{1, 0x0a, 0x01, 0, 4, 5, 0, 0});

  // .text is loaded on its own. .bss extends the memory of .data's segment.
  std::vector<Segment> segments;
  for (const auto &header : elf.program_headers)
    segments.emplace_back(header.p_flags, header.p_vaddr, header.p_filesz, header.p_memsz);
  CHECK(segments == std::vector<Segment>{
                        {to_underlying(PF_R | PF_X), 0x100, 8, 8},
                        {to_underlying(PF_R | PF_W), 0x108, 1, 5},
                    });

  // A section symbol for each output section, then each global.
  const auto index = find_named_section(elf, ".symtab");
  REQUIRE(index != 0);
  CHECK(elf.section_headers[index].sh_info == 4);
  const PackedSymbolReader<ElfBits::b32, ElfEndian::le> symtab(elf, index);
  std::vector<Symbol> symbols;
  for (const auto symbol : symtab | std::views::drop(1)) {
    const auto name = symtab.get_symbol_name(symbol);
    symbols.emplace_back(std::string_view(name.data(), name.size()), symbol.st_type(), symbol.st_shndx,
                         symbol.st_value);
  }
  CHECK(symbols == std::vector<Symbol>{
                       {"", STT_SECTION, 2, 0x100},
                       {"", STT_SECTION, 3, 0x108},
                       {"", STT_SECTION, 4, 0x109},
                       {"main", STT_NOTYPE, 2, 0x101},
                       {"value", STT_NOTYPE, 3, 0x108},
                       {"in", STT_NOTYPE, 2, 0x105},
                   });

  // A missing entry symbol from -e is a warning, and the entry point becomes the address of .text.
  auto fallback = link("missing");
  CHECK(entries_of(fallback.diagnostics) ==
        std::vector<Diagnostic>{{Severity::Warning, LinkCode::NoEntrySymbol, EntryFallback{"missing", 0x100}}});
  CHECK(entry_point(fallback) == 0x100);
  // An entry that is not a symbol is read as an integer literal.
  CHECK(entry_point(link("10")) == 10);

  // Truncated values are errors.
  auto truncated = link(std::nullopt, RelocationsPep::R_PEP10_ABS8);
  CHECK(entries_of(truncated.diagnostics) ==
        std::vector<Diagnostic>{{Severity::Error, RelocationCode::Truncated, RelocationSite{{ElfFileID{1}, 2}, 1}}});

  // Though the symbol is in an empty output section it still has an address of of 0x109. Relocation adds plus 2.
  auto empty = link(std::nullopt, RelocationsPep::R_PEP10_ABS16, "none");
  const auto relocated = reread<ElfBits::b32, ElfEndian::le>(empty);
  CHECK(section_bytes(relocated, 2)[1] == 0x0b);
  // A symbol in a discarded section has no address.
  auto discarded = link(std::nullopt, RelocationsPep::R_PEP10_ABS16, "dead");
  CHECK(entries_of(discarded.diagnostics) == std::vector<Diagnostic>{{Severity::Error, RelocationCode::NoSymbolAddress,
                                                                      RelocationSite{{ElfFileID{1}, 2}, 1}}});
}

// .text at 2 and .data at 8 flatten with zeros before, between, and in .bss after them.
TEST_CASE("Flattened segments of an executable", "[scope:core][scope:core.link][kind:int][arch:*]") {
  using enum SectionFlags;
  using enum SectionTypes;
  using namespace bits;
  pepp::tc::DiagnosticTable diag;
  auto script = pepp::tc::ldscript::parse(diag, R"(SECTIONS {
  .text 2 : { *(.text) }
  .data 8 : { *(.data) }
  .bss : { *(.bss) }
})");
  REQUIRE(diag.count() == 0);
  LinkOptions options;
  options.inputs.push_back({LinkInput::Script{std::move(script)}});
  options.inputs.push_back({object_with({{".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, 0, 1, {1, 2, 3}},
                                         {".data", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, 0, 1, {6}},
                                         {".bss", SHT_NOBITS, SHF_ALLOC | SHF_WRITE, 2}},
                                        {})});
  const auto result = do_link(std::move(options));
  for (const auto &diagnostic : result.diagnostics) UNSCOPED_INFO(describe(result, diagnostic));
  REQUIRE(result.diagnostics.empty());
  const auto elf = reread<ElfBits::b32, ElfEndian::le>(result);

  const auto bytes = flatten_segments(elf, 0x10000);
  REQUIRE(bytes.has_value());
  CHECK(*bytes == std::vector<u8>{0, 0, 1, 2, 3, 0, 0, 0, 6, 0, 0});
  // .bss ends at 11.
  CHECK(flatten_segments(elf, 11).has_value());
  CHECK(!flatten_segments(elf, 10).has_value());
}

// Link an object whose .text is relocated against call, which an executable defines 3 bytes into its .text at 0x8000.
TEST_CASE("Executable inputs", "[scope:core][scope:core.link][kind:int][arch:pep10]") {
  using enum SectionFlags;
  using enum SectionTypes;
  using namespace bits;
  const auto link = [](bool just_symbols, std::initializer_list<SymbolSpec> symbols) {
    pepp::tc::DiagnosticTable diag;
    auto script = pepp::tc::ldscript::parse(diag, "SECTIONS { .text 0x100 : { *(.text) } }");
    REQUIRE(diag.count() == 0);
    LinkOptions options;
    options.inputs.push_back({LinkInput::Script{std::move(script)}});
    options.inputs.push_back({object_with({{".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, 0, 1, {1, 2, 3}}},
                                          {{"call"}}, {{2, 1, RelocationsPep::R_PEP10_ABS16, "call"}})});
    options.inputs.push_back(
        {object_with({{".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, 0, 1, {7, 7, 7, 7}, 0x8000}}, symbols, {},
                     ElfFileType::ET_EXEC),
         just_symbols});
    const auto result = do_link(std::move(options));
    CHECK(result.diagnostics.size() == 0);
    return reread<ElfBits::b32, ElfEndian::le>(result);
  };
  const auto text_of = [](const auto &elf) {
    const auto text = section_bytes(elf, 2);
    return std::vector<u8>(text.begin(), text.end());
  };

  // The executable's .text follows the object's at 0x103, so call is at 0x106.
  const auto placed = link(false, {{"call", 2, 0x8003}});
  CHECK(symbol_values(placed).at("call") == 0x106);
  CHECK(text_of(placed) == std::vector<u8>{1, 0x06, 0x01, 7, 7, 7, 7});

  // -R does not insert sections but keeps symbols as absolutes. The undefined missing is not an error.
  const auto just_symbols = link(true, {{"call", 2, 0x8003}, {"missing"}});
  CHECK(symbol_values(just_symbols).at("call") == 0x8003);
  CHECK(text_of(just_symbols) == std::vector<u8>{1, 0x03, 0x80});
  const PackedSymbolReader<ElfBits::b32, ElfEndian::le> symtab(just_symbols,
                                                                find_named_section(just_symbols, ".symtab"));
  CHECK(u16(symtab.get_symbol(symtab.find_symbol("call")).st_shndx) == to_underlying(SectionIndices::SHN_ABS));
}

// The assembler defines .BURN as an absolute symbol, which the script reads before layout.
TEST_CASE("Script reads .BURN from the assembler", "[scope:core][scope:core.link][kind:e2e][arch:pep9]") {
  using namespace pepp::tc;
  DiagnosticTable diag;
  auto script = ldscript::parse(diag, "SECTIONS { memvec .BURN + 1 - SIZEOF(memvec) : { *(memvec) } }");
  REQUIRE(diag.count() == 0);
  ExecutableSpec spec;
  const auto source = ".SECTION \"memvec\", \"rw\"\n.BURN 0xFFFF\n.WORD 1\n.WORD 2\n";
  spec.sources.push_back(AssemblySource{"os.pep", Pep9DriverOptions{}, {}, source});
  spec.link.inputs.push_back({LinkInput::Script{std::move(script)}});
  auto result = assemble_and_link(std::move(spec));
  for (const auto &[_, diagnostic] : result.assemblies[0].diagnostics) UNSCOPED_INFO(diagnostic.message);
  if (result.link)
    for (const auto &diagnostic : result.link->diagnostics)
      UNSCOPED_INFO(pepp::link::describe(*result.link, diagnostic));
  REQUIRE(result.ok());
  const auto linked = reread<ElfBits::b32, ElfEndian::be>(*result.link);
  CHECK(u32(linked.section_headers[find_named_section(linked, "memvec")].sh_addr) == 0xFFFC);
}

#if (defined(__unix__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
TEST_CASE("Linker writes its output into a pipe", "[scope:core][scope:core.link][kind:int][arch:pep10]") {
  using enum SectionTypes;
  using enum SectionFlags;
  namespace fs = std::filesystem;
  const fs::path output = "link_pipe.out";
  fs::remove(output);
  REQUIRE(::mkfifo(output.c_str(), 0600) == 0);
  // Opening a pipe for writing blocks until it has a reader.
  const int reader = ::open(output.c_str(), O_RDONLY | O_NONBLOCK);
  REQUIRE(reader >= 0);

  LinkOptions options;
  options.output = output;
  options.inputs.push_back({LinkInput::Script{pepp::link::pep_user_script()}});
  options.inputs.push_back({object_with({{".text", SHT_PROGBITS, SHF_ALLOC, 0, 1, {1, 2, 3}}}, {})});
  const auto result = do_link(std::move(options));
  CHECK(result.ok());
  std::array<u8, 4> magic{};
  CHECK(::read(reader, magic.data(), magic.size()) == magic.size());
  CHECK(pepp::bts::has_elf_magic(magic));
  ::close(reader);
  CHECK(fs::is_fifo(output));
  fs::remove(output);
}
#endif

// An undefined reference is an Error at its relocation, but the output and the listing are still produced.
TEST_CASE("Link errors keep the output", "[scope:core][scope:core.link][kind:e2e][arch:pep10]") {
  using namespace pepp::tc;
  namespace fs = std::filesystem;
  const fs::path output = "link_errors.out";
  fs::remove(output);
  ExecutableSpec spec;
  const FormattingOptions formatting{.listings = {asmb::ListingKind::Assembler}};
  spec.sources.push_back(
      AssemblySource{"user.pep", Pep10DriverOptions{}, formatting, "LDWA missing,i\nLDWA missing,d\n"});
  spec.link.inputs.push_back({LinkInput::Script{pepp::link::pep_user_script()}});
  spec.link.output = output;
  spec.link.noinhibit_exec = true;
  auto result = assemble_and_link(std::move(spec));
  REQUIRE(result.assemblies[0].ok());
  REQUIRE(result.link);
  CHECK_FALSE(result.ok());

  // One error per reference, at the operand.
  std::vector<u64> offsets;
  for (const auto &diagnostic : result.link->diagnostics) {
    REQUIRE(diagnostic.code == DiagnosticCode{SymbolCode::Undefined});
    offsets.push_back(std::get<UndefinedReference>(diagnostic.subject).site.offset);
  }
  CHECK(offsets == std::vector<u64>{1, 4});
  // Each error is reported at its reference's line.
  u32 count = 0;
  result.for_each_diagnostic([&](const SourceDiagnostic &diagnostic) {
    ++count;
    CHECK(diagnostic.source == std::optional<std::size_t>{0});
    CHECK(diagnostic.line == count);
    CHECK(diagnostic.severity == Severity::Error);
    CHECK(diagnostic.message.ends_with(": undefined reference to `missing'"));
  });
  CHECK(count == 2);
  CHECK(fs::exists(output));
  REQUIRE(result.executable());
  CHECK(result.listing(0).has_value());
}

TEST_CASE("SIZEOF_HEADERS maps the file's headers", "[scope:core][scope:core.link][kind:int][arch:*][!throws]") {
  using namespace bits;
  using enum SectionFlags;
  using enum SectionTypes;
  const auto link_at = [](std::string_view address) {
    pepp::tc::DiagnosticTable diag;
    auto script = pepp::tc::ldscript::parse(
        diag, fmt::format("SECTIONS {{ .text {} : {{ *(.text) }} .data 0x8000 : {{ *(.data) }} }}", address));
    REQUIRE(diag.count() == 0);
    LinkOptions options;
    options.max_page_size = 0x1000;
    options.inputs.push_back({LinkInput::Script{std::move(script)}});
    options.inputs.push_back({object_with({{".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, 0, 1, {1, 2, 3}},
                                           {".data", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, 0, 1, {4}}},
                                          {})});
    return do_link(std::move(options));
  };
  auto result = link_at("0x2000 + SIZEOF_HEADERS");
  CHECK(result.diagnostics.count(Severity::Error) == 0);
  const auto elf = reread<ElfBits::b32, ElfEndian::le>(result);
  REQUIRE(elf.program_headers.size() == 2);
  const auto &first = elf.program_headers[0];
  CHECK(first.p_offset == 0);
  CHECK(first.p_vaddr == 0x2000);
  CHECK(first.p_filesz == reserved_header_size + 3);
  CHECK(elf.section_headers[find_named_section(elf, ".text")].sh_addr == 0x2000 + reserved_header_size);
  // Linux computes AT_PHDR from the PT_LOAD containing file offset e_phoff, so that segment must map the whole table.
  CHECK(elf.header.e_phoff + elf.header.e_phnum * elf.header.e_phentsize <= first.p_filesz);
  const auto text = section_bytes(elf, ".text");
  CHECK(std::vector<u8>(text.begin(), text.end()) == std::vector<u8>{1, 2, 3});

  const auto low = link_at("SIZEOF_HEADERS - 1");
  CHECK(entries_of(low.diagnostics) ==
        std::vector<Diagnostic>{
            {Severity::Fatal, LinkCode::BadLayout, ScriptMessage{{}, {}, "not enough room for program headers"}}});
}

// Both .data and .bss overlap .text; .top is beyond a 16-bit address space.
TEST_CASE("Section address checks", "[scope:core][scope:core.link][kind:int][arch:pep10]") {
  using namespace bits;
  using enum SectionFlags;
  using enum SectionTypes;
  pepp::tc::DiagnosticTable diag;
  auto script = pepp::tc::ldscript::parse(diag, R"(SECTIONS {
  .text 0x100 : { *(.text) }
  .bss 0x101 : { *(.bss) }
  .data 0x102 : { *(.data) }
  .top 0xFFFE : { *(.top) }
})");
  REQUIRE(diag.count() == 0);
  LinkOptions options;
  options.inputs.push_back({LinkInput::Script{std::move(script)}});
  options.inputs.push_back({object_with({{".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, 4},
                                         {".bss", SHT_NOBITS, SHF_ALLOC | SHF_WRITE, 1},
                                         {".data", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, 2},
                                         {".top", SHT_PROGBITS, SHF_ALLOC, 4}},
                                        {})});
  const auto result = do_link(std::move(options));
  std::vector<Diagnostic> checked;
  for (const auto &diagnostic : result.diagnostics) UNSCOPED_INFO(describe(result, diagnostic));
  for (const auto &diagnostic : result.diagnostics)
    if (diagnostic.code == DiagnosticCode{LinkCode::SectionOverlap} ||
        diagnostic.code == DiagnosticCode{LinkCode::AddressOverflow})
      checked.push_back(diagnostic);
  using enum OverlappingSections::Kind;
  const auto error = Severity::Error;
  CHECK(checked ==
        std::vector<Diagnostic>{
            {error, LinkCode::AddressOverflow, OutsideAddressSpace{{".top", 0xFFFE, 4}, 16}},
            {error, LinkCode::SectionOverlap, OverlappingSections{{".data", 0x102, 2}, {".text", 0x100, 4}, LMA}},
            {error, LinkCode::SectionOverlap, OverlappingSections{{".bss", 0x101, 1}, {".text", 0x100, 4}, VMA}},
        });
}
