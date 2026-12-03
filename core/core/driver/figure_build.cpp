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
#include <variant>
#include "core/compile/ir_linear/attr_section.hpp"
#include "core/driver/book_macros.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb/diagnostic_table.hpp"
#include "core/langs/asmb_pep/text_format.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/link/link_config.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"

namespace {
struct StandardOS {
  pepp::Architecture arch;
  pepp::tc::OSKind kind;
  // The figure name of the OS built by the old pas assembler, which is replaced by the new one in `os`.
  std::string legacy_name;
  std::string current_name;
};
// Pep/9 has no bare-metal OS.
const StandardOS standard_oses[] = {
    {pepp::Architecture::PEP10, pepp::tc::OSKind::Full, "pep10os", "nuos"},
    {pepp::Architecture::PEP10, pepp::tc::OSKind::BareMetal, "pep10baremetal", "nubm"},
    {pepp::Architecture::PEP9, pepp::tc::OSKind::Full, "pep9os", "nu"},
};
} // namespace

std::shared_ptr<const pepp::Figure> pepp::tc::find_standard_os(const Book &book, Architecture arch, OSKind kind) {
  for (const auto &entry : standard_oses)
    if (entry.arch == arch && entry.kind == kind) return book.find_figure("os", entry.current_name);
  return nullptr;
}

std::shared_ptr<const pepp::Figure> pepp::tc::find_replacement_os(const Figure &os) {
  const auto book = os.book().lock();
  if (book == nullptr) return nullptr;
  for (const auto &entry : standard_oses)
    if (entry.arch == os.arch() && entry.legacy_name == os.name_figure())
      return find_standard_os(*book, entry.arch, entry.kind);
  return nullptr;
}

std::optional<pepp::tc::ldscript::Script> pepp::tc::parse_os_script(const Figure &os, const std::string &fragment) {
  if (!os.has_fragment(fragment)) return std::nullopt;
  DiagnosticTable diagnostics;
  auto script = ldscript::parse(diagnostics, os.find_fragment(fragment)->contents());
  if (diagnostics.count() != 0) return std::nullopt;
  return script;
}

namespace {
pepp::tc::DriverConfig driver_config(pepp::Architecture arch, std::shared_ptr<pepp::tc::MacroRegistry> macros) {
  if (arch == pepp::Architecture::PEP9) return pepp::tc::Pep9DriverConfig{};
  return pepp::tc::Pep10DriverConfig{.macros = std::move(macros)};
}
} // namespace

pepp::tc::LinkedOS pepp::tc::link_pep_os(const Figure &os, const Book &book) {
  auto script = parse_os_script(os);
  if (!script) return {};
  return link_pep_os(os.arch(), os.name_full(), os.find_fragment("pep")->contents(), std::move(*script), book);
}

pepp::tc::LinkedOS pepp::tc::link_pep_os(Architecture arch, std::string name, std::string source,
                                         ldscript::Script script, const Book &book) {
  std::shared_ptr<MacroRegistry> macros;
  if (arch == Architecture::PEP10) {
    auto book_macros = std::make_shared<MacroRegistry>();
    add_book_macros(book, arch, *book_macros);
    // The OS inserts its own definitions, so it gets a child of the book's registry.
    macros = std::make_shared<MacroRegistry>(book_macros);
  }
  ExecutableSpec spec;
  const FormattingConfig formatting{.listings = {ListingKind::Assembler}};
  spec.sources.push_back({std::move(name), driver_config(arch, macros), formatting, std::move(source)});
  spec.link.inputs.push_back({link::LinkInput::Script{std::move(script)}});
  return {arch, std::make_shared<ExecutableResult>(assemble_and_link(std::move(spec))), macros};
}

pepp::tc::ExecutableResult pepp::tc::link_pep_user(std::string name, std::string source, const LinkedOS &os,
                                                   const FormattingConfig &formatting) {
  // A fresh registry per program, so that one program's .MACRO cannot leak into the next.
  auto macros = os.macros ? std::make_shared<MacroRegistry>(os.macros) : nullptr;
  ExecutableSpec spec;
  spec.sources.push_back({std::move(name), driver_config(os.arch, macros), formatting, std::move(source)});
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
  return format_object_code(*bytes, 16, terminated);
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
