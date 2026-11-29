/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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

#include <QRegularExpression>
#include <catch.hpp>
#include <fmt/format.h>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include "core/driver/executable.hpp"
#include "core/formats/elf/packed_ops.hpp"
#include "core/langs/asmb/diagnostic_table.hpp"
#include "core/langs/ldscript/parser.hpp"
#include "core/link/diagnostics_describe.hpp"
#include "core/resources/figures/book.hpp"
#include "core/resources/figures/builtin_registry.hpp"
#include "help/builtins/figure_wrappers.hpp"
#include "toolchain/helpers/asmb.hpp"
#include "toolchain/macro/registry.hpp"

// Compares the new assembler's bytes against pas's, per address, for the CS5E figures and OS. pas assembles the book's
// OS, while the new assembler links the OS rewritten for linker scripts (os:nu).
namespace {
static const auto lf = QRegularExpression("\r");
using ByteMap = std::map<u32, u8>;
using Symdefs = std::vector<std::pair<std::string, u32>>;
// The OS does not export its MMIO ports, so user programs see them as constants from the CS5E memory map.
const Symdefs os_ports = {{"charIn", 0xFC15}, {"charOut", 0xFC16}};

QString text_of(const pepp::Figure &figure) {
  return QString::fromStdString(figure.find_fragment("pep")->contents()).replace(lf, "");
}

// pas's bytes are contiguous from the program's lowest address.
ByteMap bytes_of_pas(const QList<quint8> &bytes, u32 offset) {
  ByteMap ret;
  for (qsizetype it = 0; it < bytes.size(); it++) ret[offset + it] = bytes[it];
  return ret;
}

// Assemble and link source, then read every allocated section's bytes at its address.
// Read NOBITS sections as zeros, which is the behavior of the loader.
ByteMap bytes_of_core(const std::string &source, const Symdefs &symdefs, std::optional<std::string> script) {
  pepp::tc::ExecutableSpec spec;
  spec.sources.push_back({"source.pep", pepp::tc::Pep9DriverConfig{.symdefs = symdefs}, {}, source});
  if (script) {
    pepp::tc::DiagnosticTable diag;
    auto parsed = pepp::tc::ldscript::parse(diag, *script);
    REQUIRE(diag.count() == 0);
    spec.link.inputs.push_back({pepp::link::LinkInput::Script{std::move(parsed)}});
  }
  auto result = pepp::tc::assemble_and_link(std::move(spec));
  for (const auto &[_, diagnostic] : result.assemblies[0].diagnostics) UNSCOPED_INFO(diagnostic.message);
  if (result.link)
    for (const auto &diagnostic : result.link->diagnostics)
      UNSCOPED_INFO(pepp::link::describe(*result.link, diagnostic));
  REQUIRE(result.ok());
  ByteMap ret;
  const auto read = [&](const auto &file) {
    using namespace pepp::bts;
    for (u16 index = 1; index < file->section_headers.size(); ++index) {
      const auto &header = file->section_headers[index];
      const u64 flags = header.sh_flags;
      const bool alloc = flags & bits::to_underlying(SectionFlags::SHF_ALLOC);
      if (!alloc) continue;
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

// Describes the first address at which pas and core differ, since Catch2 cannot print a map.
std::string first_difference(const ByteMap &pas, const ByteMap &core) {
  for (const auto &[address, byte] : pas)
    if (auto found = core.find(address); found == core.end())
      return fmt::format("{:#06x}: pas {:#04x}, core has no byte", address, byte);
    else if (found->second != byte)
      return fmt::format("{:#06x}: pas {:#04x}, core {:#04x}", address, byte, found->second);
  for (const auto &[address, byte] : core)
    if (!pas.contains(address)) return fmt::format("{:#06x}: core {:#04x}, pas has no byte", address, byte);
  return "none";
}
} // namespace

TEST_CASE("Pep/9 new assembler matches pas", "[scope:core][scope:core.langs][kind:e2e][arch:pep9]") {
  auto bookReg = pepp::BuiltinRegistry(builtins::QtFilesystemProvider::create());
  auto book = bookReg.find_book("Computer Systems, 5th Edition");
  REQUIRE(book != nullptr);
  // CS5E has no macros.
  auto reg = QSharedPointer<macro::Registry>::create();

  SECTION("CS5E OS") {
    const auto os = book->find_figure("os", "pep9os");
    const auto nu = book->find_figure("os", "nu");
    REQUIRE(os != nullptr);
    REQUIRE(nu != nullptr);
    helpers::AsmHelper helper(reg, text_of(*os), pepp::Architecture::PEP9);
    REQUIRE(helper.assemble());
    const auto bytes = helper.bytes(true);
    // The OS ends in .BURN 0xFFFF, so its last byte is at 0xFFFF.
    const auto pas = bytes_of_pas(bytes, 0x1'0000 - bytes.size());
    const auto core = bytes_of_core(text_of(*nu).toStdString(), {}, nu->find_fragment("ld")->contents());
    INFO("first difference " << first_difference(pas, core));
    CHECK(pas == core);
  }

  for (auto &figure : book->figures()) {
    if (figure->is_os() || !figure->has_fragment("pep") || !figure->default_os()) continue;
    DYNAMIC_SECTION("Figure " << figure->name_chapter() << "." << figure->name_figure()) {
      helpers::AsmHelper helper(reg, text_of(*figure->default_os()), pepp::Architecture::PEP9);
      helper.setUserText(text_of(*figure));
      REQUIRE(helper.assemble());
      const auto pas = bytes_of_pas(helper.bytes(false), 0);
      const auto core = bytes_of_core(text_of(*figure).toStdString(), os_ports, {});
      INFO("first difference " << first_difference(pas, core));
      CHECK(pas == core);
    }
  }
}
