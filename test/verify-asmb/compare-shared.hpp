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

#include <catch.hpp>
#include <fmt/format.h>
#include <map>
#include <memory>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include "core/compile/macro/macro_registry.hpp"
#include "core/driver/executable.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb/diagnostic_table.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/link/diagnostics_describe.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/figure.hpp"
#include "core/resources/figures/fragment.hpp"

// Log every assembler and linker diagnostic of result
void report_diagnostics(const pepp::tc::ExecutableResult &result, std::string_view prefix = {});

pepp::tc::ldscript::Script parse_script(const std::string &text);

// Read every allocated section of result's executable at its address. Must be ok().
// Read NOBITS sections as zeros, which is the behavior of the loader.
std::map<u32, u8> linked_bytes(const pepp::tc::ExecutableResult &result);

// Describe the first address at which pas and core differ, since Catch2 cannot print a map.
std::string first_difference(const std::map<u32, u8> &pas, const std::map<u32, u8> &core);

// Book macros still use the old assembler's $N arguments. Convert to \argN for the new parser.
void add_book_macros(const pepp::Book &book, pepp::tc::MacroRegistry &registry);

// Assemble and link a CS6E OS figure with its own linker script. Must assemble and link without errors.
pepp::tc::ExecutableResult link_pep10_os(const pepp::Figure &os_figure,
                                         std::shared_ptr<pepp::tc::MacroRegistry> book_macros);

// Assemble and link a user program against os with pep10_user_script() and -R.
// os_macros must come from os's .debug_macro.
pepp::tc::ExecutableResult link_pep10_user(const pepp::Figure &figure, const pepp::tc::ExecutableResult &os,
                                           std::shared_ptr<const pepp::tc::MacroRegistry> os_macros);

inline void report_diagnostics(const pepp::tc::ExecutableResult &result, std::string_view prefix) {
  for (const auto &assembly : result.assemblies)
    for (const auto &[_, diagnostic] : assembly.diagnostics) UNSCOPED_INFO(prefix << diagnostic.message);
  if (result.link)
    for (const auto &diagnostic : result.link->diagnostics)
      UNSCOPED_INFO(prefix << pepp::link::describe(*result.link, diagnostic));
}

inline pepp::tc::ldscript::Script parse_script(const std::string &text) {
  pepp::tc::DiagnosticTable diag;
  auto parsed = pepp::tc::ldscript::parse(diag, text);
  REQUIRE(diag.count() == 0);
  return parsed;
}

inline std::map<u32, u8> linked_bytes(const pepp::tc::ExecutableResult &result) {
  std::map<u32, u8> ret;
  const auto read = [&](const auto &file) {
    using namespace pepp::bts;
    for (u16 index = 1; index < file->section_headers.size(); ++index) {
      const auto &header = file->section_headers[index];
      const u64 flags = header.sh_flags;
      if (!(flags & bits::to_underlying(SectionFlags::SHF_ALLOC))) continue;
      const u64 address = header.sh_addr, size = header.sh_size;
      if (u32(header.sh_type) == bits::to_underlying(SectionTypes::SHT_NOBITS))
        for (u64 it = 0; it < size; it++) ret[static_cast<u32>(address + it)] = 0;
      else if (u32(header.sh_type) == bits::to_underlying(SectionTypes::SHT_PROGBITS)) {
        const auto bytes = section_bytes(*file, index);
        for (u64 it = 0; it < bytes.size(); it++) ret[static_cast<u32>(address + it)] = bytes[it];
      }
    }
  };
  std::visit(read, result.open());
  return ret;
}

inline std::string first_difference(const std::map<u32, u8> &pas, const std::map<u32, u8> &core) {
  for (const auto &[address, byte] : pas)
    if (auto found = core.find(address); found == core.end())
      return fmt::format("{:#06x}: pas {:#04x}, core has no byte", address, byte);
    else if (found->second != byte)
      return fmt::format("{:#06x}: pas {:#04x}, core {:#04x}", address, byte, found->second);
  for (const auto &[address, byte] : core)
    if (!pas.contains(address)) return fmt::format("{:#06x}: core {:#04x}, pas has no byte", address, byte);
  return "none";
}

inline void add_book_macros(const pepp::Book &book, pepp::tc::MacroRegistry &registry) {
  static const std::regex positional(R"(\$([0-9]+))");
  for (const auto &file : book.macros()) {
    if (file->arch != pepp::Architecture::PEP10) continue;
    auto definition = std::make_shared<pepp::tc::MacroDefinition>();
    definition->name = file->name.starts_with("@") ? file->name : "@" + file->name;
    for (int it = 1; it <= file->argcount; it++) definition->arguments.push_back({.name = "arg" + std::to_string(it)});
    definition->body = std::regex_replace(file->body, positional, R"(\arg$1)");
    registry.insert(definition);
  }
}

inline pepp::tc::ExecutableResult link_pep10_os(const pepp::Figure &os_figure,
                                                std::shared_ptr<pepp::tc::MacroRegistry> book_macros) {
  using namespace pepp::tc;
  ExecutableSpec spec;
  // The OS inserts its own definitions, so it gets a child of the book's registry.
  const Pep10DriverConfig config{.macros = std::make_shared<MacroRegistry>(book_macros)};
  spec.sources.push_back({os_figure.name_full(), config, {}, os_figure.find_fragment("pep")->contents()});
  spec.link.inputs.push_back({pepp::link::LinkInput::Script{parse_script(os_figure.find_fragment("ld")->contents())}});
  auto os = assemble_and_link(std::move(spec));
  report_diagnostics(os, "OS: ");
  REQUIRE(os.ok());
  return os;
}

inline pepp::tc::ExecutableResult link_pep10_user(const pepp::Figure &figure, const pepp::tc::ExecutableResult &os,
                                                  std::shared_ptr<const pepp::tc::MacroRegistry> os_macros) {
  using namespace pepp::tc;
  // A fresh registry per figure, so that one figure's .MACRO cannot leak into the next.
  auto macros = std::make_shared<MacroRegistry>(os_macros);
  ExecutableSpec spec;
  spec.sources.push_back(
      {figure.name_full(), Pep10DriverConfig{.macros = macros}, {}, figure.find_fragment("pep")->contents()});
  spec.link.inputs.push_back({pepp::link::LinkInput::Script{pepp::link::pep10_user_script()}});
  spec.link.inputs.push_back({os.open(), true});
  auto result = assemble_and_link(std::move(spec));
  report_diagnostics(result);
  return result;
}
