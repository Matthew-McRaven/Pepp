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

#include "core/driver/figure_build.hpp"
#include <fmt/format.h>
#include <variant>
#include "core/compile/diagnostic/diagnostic_table.hpp"
#include "core/compile/ir_machine/section_flags.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb_pep/parser.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/link/link_options.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"

namespace {
struct StandardOS {
  pepp::Architecture arch;
  pepp::tc::OSKind kind;
  std::string name;
};
// Pep/9 has no bare-metal OS.
const StandardOS standard_oses[] = {
    {pepp::Architecture::PEP10, pepp::tc::OSKind::Full, "pep10os"},
    {pepp::Architecture::PEP10, pepp::tc::OSKind::BareMetal, "pep10baremetal"},
    {pepp::Architecture::PEP9, pepp::tc::OSKind::Full, "pep9os"},
};
} // namespace

std::shared_ptr<const pepp::Figure> pepp::tc::find_standard_os(const Book &book, Architecture arch, OSKind kind) {
  for (const auto &entry : standard_oses)
    if (entry.arch == arch && entry.kind == kind) return book.find_figure("os", entry.name);
  return nullptr;
}


std::optional<pepp::tc::ldscript::Script> pepp::tc::parse_os_script(const Figure &os, const std::string &fragment) {
  if (!os.has_fragment(fragment)) return std::nullopt;
  DiagnosticTable diagnostics;
  auto script = ldscript::parse(diagnostics, os.find_fragment(fragment)->contents());
  if (diagnostics.count() != 0) return std::nullopt;
  return script;
}

std::expected<std::shared_ptr<pepp::tc::MacroTable>, std::string> pepp::tc::pep10_book_macros(const Book &book) {
  auto ret = std::make_shared<MacroTable>();
  for (const auto &file : book.macros()) {
    if (file->arch != Architecture::PEP10) continue;
    // The parser inserts without attributes, so parse into a scratch table and insert into ret with them.
    const auto scratch = std::make_shared<MacroTable>();
    DiagnosticTable diagnostics;
    asmb::Context ctx(scratch);
    asmb_pep::Parser pep_parser(ctx, support::SeekableData{file->text});
    pep_parser.parse(diagnostics);
    for (const auto &[where, diagnostic] : diagnostics)
      if (diagnostic.severity >= Severity::Error)
        return std::unexpected(fmt::format("book macro line {}: {}", where.span.lower().row + 1, diagnostic.message));
    const MacroAttributes attributes{file->arch, file->family, file->hidden};
    for (const auto &record : scratch->records())
      if (!ret->insert(record.definition, MacroTable::SearchMode::LocalThenParent, attributes))
        return std::unexpected(fmt::format("book macro {} is defined twice", record.definition->name));
  }
  return ret;
}

std::string pepp::tc::format_macro_definition(const MacroDefinition &definition) {
  std::string parameters;
  for (const auto &parameter : definition.parameters) parameters += (parameters.empty() ? " " : ", ") + parameter.name;
  return fmt::format(".MACRO {}{}\n{}\n.ENDM\n", definition.name, parameters, definition.body);
}

namespace {
pepp::tc::DriverOptions driver_options(pepp::Architecture arch, std::shared_ptr<pepp::tc::MacroTable> macros) {
  if (arch == pepp::Architecture::PEP9) return pepp::tc::Pep9DriverOptions{};
  return pepp::tc::Pep10DriverOptions{.macros = std::move(macros)};
}
} // namespace

pepp::tc::LinkedOS pepp::tc::link_pep_os(const Figure &os, const Book &book) {
  auto script = parse_os_script(os);
  if (!script) return {};
  return link_pep_os(os.arch(), os.name_full(), os.find_fragment("pep")->contents(), std::move(*script), book);
}

pepp::tc::LinkedOS pepp::tc::link_pep_os(Architecture arch, std::string name, std::string source,
                                         ldscript::Script script, const Book &book) {
  std::shared_ptr<MacroTable> macros;
  if (arch == Architecture::PEP10) {
    auto book_macros = pep10_book_macros(book);
    if (!book_macros) return {};
    // The OS inserts its own definitions, so it gets a child of the book's table.
    macros = std::make_shared<MacroTable>(std::move(*book_macros));
  }
  ExecutableSpec spec;
  auto formatting = default_formatting(arch);
  formatting.listings = {asmb::ListingKind::Assembler};
  spec.sources.push_back(AssemblySource{std::move(name), driver_options(arch, macros), formatting, std::move(source)});
  spec.link.inputs.push_back({link::LinkInput::Script{std::move(script)}});
  return {arch, std::make_shared<ExecutableResult>(assemble_and_link(std::move(spec))), macros};
}

pepp::tc::FormattingOptions pepp::tc::user_formatting(Architecture arch) {
  auto ret = default_formatting(arch);
  ret.listings = {asmb::ListingKind::Assembler, asmb::ListingKind::Hex, asmb::ListingKind::Binary};
  return ret;
}

pepp::tc::ExecutableResult pepp::tc::link_pep_user(std::string name, std::string source, const LinkedOS &os) {
  return link_pep_user(std::move(name), std::move(source), os, user_formatting(os.arch));
}

pepp::tc::ExecutableResult pepp::tc::link_pep_user(std::string name, std::string source, const LinkedOS &os,
                                                   const FormattingOptions &formatting) {
  // A fresh table per program, so that one program's .MACRO cannot leak into the next.
  auto macros = os.macros ? std::make_shared<MacroTable>(os.macros) : nullptr;
  ExecutableSpec spec;
  spec.sources.push_back(
      AssemblySource{std::move(name), driver_options(os.arch, macros), formatting, std::move(source)});
  spec.link.inputs.push_back({link::LinkInput::Script{link::pep_user_script()}});
  // Like -R, take the OS's symbols without its sections.
  spec.link.inputs.push_back({os.executable->open(), true});
  return assemble_and_link(std::move(spec));
}

std::expected<std::vector<u8>, std::string> pepp::tc::pep_object_bytes(const ExecutableResult &program) {
  return std::visit([](const auto &file) { return bts::flatten_segments(*file, 0x10000); }, program.open());
}

std::expected<std::string, std::string> pepp::tc::pep_object_code(const ExecutableResult &program, bool terminated) {
  const auto bytes = pep_object_bytes(program);
  if (!bytes) return std::unexpected(bytes.error());
  return asmb_pep::format_object_code(*bytes, 16, terminated);
}

pepp::bts::AnyInputElf pepp::tc::pep_object_elf(Architecture arch, std::span<const u8> bytes) {
  using namespace bts;
  using namespace bits;
  using enum pepp::bts::SectionFlags;
  const auto machine = arch == pepp::Architecture::PEP9 ? ElfMachineType::EM_PEP9 : ElfMachineType::EM_PEP10;
  PackedGrowableElfFile<ElfBits::b32, ElfEndian::be> elf(ElfFileType::ET_REL, machine, ElfABI::ELFOSABI_NONE);
  ensure_section_header_table(elf);
  const auto text = add_named_section(elf, ".text", SectionTypes::SHT_PROGBITS);
  // Matches the flags the assembler gives an implicit .text.
  elf.section_headers[text].sh_flags = (u64)(SHF_ALLOC | SHF_WRITE | SHF_EXECINSTR);
  elf.section_headers[text].sh_addralign = 1;
  elf.section_data[text]->append(bytes);
  return to_input_elf(elf);
}
