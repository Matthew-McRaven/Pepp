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

#include "core/link/riscv_file_info.hpp"
#include <catch.hpp>
#include <list>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "core/formats/elf/enums_eheader.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace {
using namespace pepp::bts;
using namespace pepp::link;
using enum RISCVAttributeTag;
using enum RISCVFlags;
using namespace bits;
using Attributes = std::map<u64, RISCVAttributeValue>;

// Returns the file and message of each diagnostic.
std::vector<std::pair<std::string, std::string>> messages_in(const Diagnostics &diagnostics) {
  std::vector<std::pair<std::string, std::string>> ret;
  for (const auto &diagnostic : diagnostics) {
    const auto &subject = std::get<ScriptMessage>(diagnostic.subject);
    ret.emplace_back(subject.file, subject.message);
  }
  return ret;
}
} // namespace

TEST_CASE("Merge RISC-V e_flags", "[scope:core][scope:core.link][kind:unit][arch:rv]") {
  const std::vector<RISCVFileInfo> files{{"a.o", 0},
                                         {"b.o", to_underlying(EF_RISCV_RVC)},
                                         {"c.o", to_underlying(EF_RISCV_FLOAT_ABI_SINGLE | EF_RISCV_TSO)},
                                         {"d.o", to_underlying(EF_RISCV_RVE)}};
  Diagnostics diagnostics;
  CHECK(merge_e_flags(diagnostics, files) == to_underlying(EF_RISCV_RVC | EF_RISCV_TSO));
  CHECK(messages_in(diagnostics) == std::vector<std::pair<std::string, std::string>>{
                                        {"c.o", "cannot link single-float modules with soft-float modules"},
                                        {"d.o", "cannot link RVE with other target"}});
  CHECK(diagnostics.count(Severity::Error) == 2);
}

TEST_CASE("Merge RISC-V attributes", "[scope:core][scope:core.link][kind:unit][arch:rv]") {
  // Each RISCVFileInfo views one of these sections, and a list never moves its elements.
  std::list<BlockStorage> sections;
  const auto file = [&](std::string name, const Attributes &attributes) {
    auto &section = sections.emplace_back();
    append_riscv_attributes(section, attributes);
    return RISCVFileInfo{std::move(name), 0, section.get(0, section.size())};
  };
  const u64 arch = to_underlying(Arch), stack_align = to_underlying(StackAlign), priv_spec = to_underlying(PrivSpec),
            unaligned_access = to_underlying(UnalignedAccess);
  const std::vector<u8> malformed{'B'};
  const std::vector<RISCVFileInfo> files{
      file("a.o", {{arch, "rv32i2p0"}, {priv_spec, u64{1}}}),
      {"none.o"},
      file("b.o", {{arch, "rv32i2p1_m2p0_zmmul1p0"}, {stack_align, u64{16}}, {priv_spec, u64{2}}}),
      file("c.o", {{unaligned_access, u64{1}}, {stack_align, u64{4}}, {40, u64{1}}}),
      file("d.o", {{arch, "rv64i2p1"}}),
      {"e.o", 0, malformed}};
  Diagnostics diagnostics;
  CHECK(merge_riscv_attributes(diagnostics, files) ==
        Attributes{
            {arch, "rv32i2p1_m2p0_zmmul1p0"}, {stack_align, u64{16}}, {priv_spec, u64{1}}, {unaligned_access, u64{1}}});
  CHECK(messages_in(diagnostics) == std::vector<std::pair<std::string, std::string>>{
                                        {"b.o", "uses a different version of the privileged specification"},
                                        {"c.o", "uses a 4-byte stack alignment but the output uses 16 bytes"},
                                        {"c.o", "unknown RISCV ABI object attribute 40"},
                                        {"d.o", "ABI requires '-march=rv32'"},
                                        {"e.o", "ignoring .riscv.attributes: unknown attributes version"}});
  CHECK(diagnostics.count(Severity::Error) == 3);
  CHECK(merge_riscv_attributes(diagnostics, std::vector<RISCVFileInfo>{{"none.o"}}).empty());

  // An output of nullopt means the two files are incompatible.
  struct Case {
    RISCVAttributeTag tag;
    u64 first, second;
    std::optional<u64> output;
  };
  const Case cases[] = {{AtomicABI, 0, 3, 3}, {AtomicABI, 1, 2, 1},  {AtomicABI, 1, 3, {}},
                        {AtomicABI, 2, 3, 3}, {X3RegUsage, 0, 3, 3}, {X3RegUsage, 1, 2, {}}};
  for (const auto &[tag, first, second, output] : cases) {
    CAPTURE(to_underlying(tag), first, second);
    for (const auto &[a, b] : {std::pair{first, second}, std::pair{second, first}}) {
      Diagnostics errors;
      const std::vector<RISCVFileInfo> pair{file("a.o", {{to_underlying(tag), a}}),
                                            file("b.o", {{to_underlying(tag), b}})};
      const auto merged = merge_riscv_attributes(errors, pair);
      CHECK(errors.count(Severity::Error) == (output ? 0 : 1));
      if (output) CHECK(merged == Attributes{{to_underlying(tag), *output}});
    }
  }
}
