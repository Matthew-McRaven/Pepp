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

#include "core/driver/c_driver.hpp"
#include <algorithm>
#include <array>
#include <catch/catch.hpp>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
#include "assemble.hpp"
#include "core/compile/ir_tac/opcode.hpp"
#include "core/compile/ir_tac/pass_pipeline.hpp"
#include "core/compile/remarks/pass_log.hpp"
#include "core/compile/target/data_layout.hpp"
#include "core/formats/dwarf/call_frame.hpp"
#include "core/formats/dwarf/die_cu.hpp"
#include "core/formats/dwarf/expression.hpp"
#include "core/formats/dwarf/symbols.hpp"
#include "core/formats/elf/packed_io.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/pp/preproc.hpp"

namespace {
using namespace pepp::tc;

DriverResult compile_string(std::string source, const CDriverOptions &options,
                            const DataLayout &layout = pep10_data_layout()) {
  c::CompileContext ctx(layout);
  c::Preprocessor pp(ctx);
  return compile(ctx, pp, pp.open_string("main.c", std::move(source)), options);
}

// Returns the start address and line of each row of one file.
std::vector<std::pair<u64, u32>> rows_of(const std::vector<pepp::bts::LineRow> &table, u32 file) {
  std::vector<std::pair<u64, u32>> ret;
  for (const auto &row : table)
    if (row.file == file) ret.emplace_back(row.start, row.line);
  return ret;
}

// Returns the location and offset of each DW_CFA_def_cfa_offset, grouped by FDE.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
std::vector<std::vector<std::pair<u64, u64>>> frame_rows(const pepp::bts::PackedElf<B, E> &elf) {
  std::vector<std::vector<std::pair<u64, u64>>> ret;
  for (const auto &entry : pepp::bts::CallFrameReader<E>(pepp::bts::section_bytes(elf, ".debug_frame"))) {
    REQUIRE(entry.has_value());
    if (!entry->fde) continue;
    auto &rows = ret.emplace_back();
    u64 location = entry->initial_location();
    for (const auto &instruction :
         pepp::bts::CallFrameInstructionReader<E>(entry->instructions(), entry->cie.address_size)) {
      REQUIRE(instruction.has_value());
      location = pepp::bts::next_location(*instruction, entry->cie, location);
      if (instruction->opcode == pepp::bts::CallFrameOpcodes::DW_CFA_def_cfa_offset)
        rows.emplace_back(location, instruction->operands[0]);
    }
  }
  return ret;
}

// Returns the text " start-end" for each address range of a lexical block, both ends included.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
std::string block_ranges(const pepp::bts::PackedElf<B, E> &elf, const pepp::bts::DebugInfoEntry &block) {
  using enum pepp::bts::AttributeNames;
  if (const auto *low = block.find(DW_AT_low_pc))
    return fmt::format(" {}-{}", low->number, low->number + block.find(DW_AT_high_pc)->number - 1);
  const auto *ranges = block.find(DW_AT_ranges);
  if (!ranges) return "";
  std::string ret;
  pepp::bts::ByteCursor cursor{pepp::bts::section_bytes(elf, ".debug_rnglists").subspan(ranges->number)};
  while (cursor.template fixed<u8>() == std::to_underlying(pepp::bts::RangeListEntries::DW_RLE_start_length)) {
    const u64 start = cursor.template fixed<pepp::bts::U16<E>>();
    ret += fmt::format(" {}-{}", start, start + cursor.uleb() - 1);
  }
  return ret;
}

// Lists each parameter and local with any DW_OP_fbreg operand, and the ranges of each lexical block.
template <pepp::bts::ElfBits B, pepp::bts::ElfEndian E>
std::vector<std::string> frame_locations(const pepp::bts::PackedElf<B, E> &elf) {
  using enum pepp::bts::Tags;
  using enum pepp::bts::AttributeNames;
  const pepp::bts::CompileUnitReader<E> units(pepp::bts::section_bytes(elf, ".debug_info"),
                                              pepp::bts::section_bytes(elf, ".debug_abbrev"));
  const auto reader = units.unit(0);
  REQUIRE(reader.has_value());
  std::vector<std::string> ret;
  for (const auto &entry : *reader) {
    REQUIRE(entry.has_value());
    if (entry->tag == DW_TAG_lexical_block) ret.push_back("block" + block_ranges(elf, *entry));
    if (entry->tag != DW_TAG_formal_parameter && entry->tag != DW_TAG_variable) continue;
    auto &text = ret.emplace_back(entry->find(DW_AT_name)->string);
    const auto *location = entry->find(DW_AT_location);
    if (!location) continue;
    pepp::bts::ByteCursor cursor{location->block};
    const auto operation = pepp::bts::read_operation<E>(cursor, reader->address_size());
    REQUIRE(operation.op == pepp::bts::Operations::DW_OP_fbreg);
    text += fmt::format(" {}", static_cast<i64>(operation.operands[0]));
  }
  return ret;
}
} // namespace

TEST_CASE("C driver", "[scope:core][scope:core.driver][kind:int][arch:pep10]") {
  const std::string source = "int f(int x) { int y = x; return y; }\n";
  std::string il;
  CDriverOptions options{
      .level = tac::OptimizationLevel::O1, .opt_bisect = {.intervals = pepp::core::IntervalSet<u32>{}}, .tac = &il};

  auto unoptimized = compile_string(source, options);
  CHECK(unoptimized.elf() != nullptr);
  CHECK(il.contains(tac::opcode_info(tac::Opcode::Alloc).name));

  // Inlining removes twice(), whose entry then has no address.
  auto described = compile_string("extern int used;\nstatic int twice(int n) { return 2 * n; }\n"
                                  "int f(int n) { return twice(n) + used; }\nint g(void) { return used; }\n",
                                  {.level = tac::OptimizationLevel::O2, .debug_files = {.source = "main.c"}});
  REQUIRE(described.elf() != nullptr);
  const auto file = pepp::bts::to_input_elf(described.elf()->elf);
  const auto units = std::visit([](const auto &elf) { return pepp::bts::read_symbols(*elf); }, file);
  REQUIRE(units.has_value());
  // The second unit is the assembly's.
  REQUIRE(units->size() == 2);
  CHECK(units->back().symbols.empty());
  CHECK(units->front().declarations == std::vector<std::string_view>{"used"});
  const auto &symbols = units->front().symbols;
  REQUIRE(symbols.size() == 2);
  CHECK(symbols[0].name == "f");
  CHECK(symbols[0].value == 0);
  CHECK(symbols[1].name == "g");
  // g follows f.
  CHECK(symbols[1].value > 0);

  remarks::PassLog log;
  options.opt_bisect.intervals->insert(1, 3);
  options.log = &log;
  auto partly_optimized = compile_string(source, options);
  CHECK(partly_optimized.elf() != nullptr);
  // Run 0 holds the input.
  CHECK(log.runs.size() == 1 + tac::default_passes(options.level, pep10_data_layout(), options.opt_bisect).size());

  options.needs_object = false;
  options.log = nullptr;
  auto without_object = compile_string(source, options);
  CHECK(without_object.ok());
  CHECK(without_object.elf() == nullptr);
}

TEST_CASE("Source lines of a C program", "[scope:core][scope:core.driver][kind:int][arch:*]") {
  const std::string source =
      "int g(int);\nvoid k(void);\nint f(int n) {\n  int sum;\n  sum = g(n);\n  k();\n"
      "  return\n    sum;\n}\nint h(void) { k(); return 1; }\nvoid m(void) {\n  int x;\n  k();\n  return;\n}\n";
  struct Target {
    std::string_view name;
    DataLayout layout;
    DriverOptions assembler_options;
    std::string_view call, loc_directive, file_directive;
    // Omits lines 4 and 12, which only declare an object.
    std::vector<u32> lines;
  };
  // Pep/10 loads the value as part of the return on line 7, while RV32 first loads it on line 8.
  const std::array targets{Target{"pep10",
                                  pep10_data_layout(),
                                  Pep10DriverOptions{.debug_files = {.source = "main.s"}},
                                  "CALL",
                                  ".LOC",
                                  ".FILE",
                                  {3, 5, 6, 7, 10, 11, 13, 14}},
                           Target{"rv32",
                                  rv32_data_layout(),
                                  RISCVDriverOptions{.debug_files = {.source = "main.s"}},
                                  "call",
                                  ".loc",
                                  ".file",
                                  {3, 5, 6, 8, 7, 10, 11, 13, 14}}};
  for (const auto &target : targets) {
    CAPTURE(target.name);
    CDriverOptions options{.debug_files = {.source = "main.c"}, .formatting = {.source = true}};
    auto plain = compile_string(source, options, target.layout);
    const auto rows = rows_of(asmb_test::line_tables(plain, "main.c").at(0), 1);
    std::vector<u32> lines;
    for (const auto &[address, line] : rows)
      if (lines.empty() || lines.back() != line) lines.push_back(line);
    CHECK(lines == target.lines);
    // The list skips a repeated line, so look up the first row of a prologue by address.
    CHECK(std::ranges::contains(rows, std::pair<u64, u32>{asmb_test::value_of(plain, "f"), 3}));
    CHECK(std::ranges::contains(rows, std::pair<u64, u32>{asmb_test::value_of(plain, "h"), 10}));
    // The prologue of m gets the line of its name, though its body starts on the next.
    CHECK(std::ranges::contains(rows, std::pair<u64, u32>{asmb_test::value_of(plain, "m"), 11}));

    options.debug_files.loc_directives = true;
    auto located = compile_string(source, options, target.layout);
    CHECK(rows_of(asmb_test::line_tables(located, "main.c").at(0), 1) == rows);
    REQUIRE(located.formatted_source.has_value());
    auto text = *located.formatted_source;
    auto reassembled = assemble(target.assembler_options, {}, fmt::format("{}\n", fmt::join(text, "\n")));
    const auto tables = asmb_test::line_tables(reassembled, "main.s");
    REQUIRE(tables.size() == 2);
    CHECK(rows_of(tables[0], 2) == rows);
    // An object's assembly unit numbers the lines of the -S text.
    const auto assembly = asmb_test::line_tables(located, "main.s");
    REQUIRE(assembly.size() == 1);
    CHECK(assembly[0] == tables[1]);
    // The epilogue of m follows its call, so the .loc of `return;` does too.
    const auto starts_epilogue = [&](const std::string &previous, const std::string &line) {
      return previous.contains(target.call) && line.contains(target.loc_directive) && line.ends_with("1 14");
    };
    CHECK(std::ranges::adjacent_find(text, starts_epilogue) != text.end());
    std::erase_if(text, [&](const std::string &line) {
      return line.contains(target.loc_directive) || line.contains(target.file_directive);
    });
    CHECK(text == plain.formatted_source);
  }
}

TEST_CASE("Call frame information of a C program", "[scope:core][scope:core.driver][kind:int][arch:pep10]") {
  const std::string source = "int g(int, int);\nint f(int n) {\n  if (n) return g(n, 1);\n  return 0;\n}\n"
                             "int h(void) { return 1; }\n";
  auto compiled = compile_string(source, {.debug_files = {.source = "main.c"}});
  REQUIRE(compiled.elf() != nullptr);
  const auto file = pepp::bts::to_input_elf(compiled.elf()->elf);
  const auto rows = std::visit([](const auto &elf) { return frame_rows(*elf); }, file);
  REQUIRE(rows.size() == 2);
  // The rows follow the frame's SUBSP, the push and pop around the call, and the epilogue of each return.
  CHECK(rows[0] == std::vector<std::pair<u64, u64>>{{3, 4}, {15, 6}, {30, 4}, {33, 2}, {34, 4}, {40, 2}});
  // h has no frame, so the CIE describes all of it.
  CHECK(rows[1].empty());
}

TEST_CASE("Locations of the parameters and locals of a C program",
          "[scope:core][scope:core.driver][kind:int][arch:pep10]") {
  const std::string source =
      "struct pair { int x, y; };\nvoid g(int *);\n"
      "int f(char first, struct pair second, int third) {\n"
      "  int kept = first, promoted = third;\n  for (int i = 0; i < 2; ++i) {\n"
      "    char kept[3];\n    kept[0] = 1;\n    if (first) return kept[0];\n    promoted += kept[0];\n  }\n"
      "  g(&kept);\n  return kept + promoted + second.y;\n}\n";
  CDriverOptions options{.debug_files = {.source = "main.c"}};
  const auto locations = [&] {
    auto compiled = compile_string(source, options);
    REQUIRE(compiled.elf() != nullptr);
    const auto file = pepp::bts::to_input_elf(compiled.elf()->elf);
    return std::visit([](const auto &elf) { return frame_locations(*elf); }, file);
  };
  // `second` starts at the canonical frame address. The loop's increment splits the body into two ranges.
  CHECK(locations() == std::vector<std::string>{"first -16", "second 0", "third -14", "kept -12", "promoted -10",
                                                "block 24-84", "i -8", "block 39-65 78-84", "kept -6"});
  options.level = tac::OptimizationLevel::O1;
  CHECK(locations() == std::vector<std::string>{"first", "second 0", "third", "kept -8", "promoted", "block 21-54", "i",
                                                "block 27-32 48-54", "kept"});
}

TEST_CASE("C driver errors", "[scope:core][scope:core.driver][kind:int][arch:pep10][!throws]") {
  auto rejected = compile_string("int f(void) { return x; }\n", {});
  CHECK_FALSE(rejected.ok());
  CHECK(rejected.unchecked_elf() == nullptr);
  REQUIRE(rejected.diagnostics.count() > 0);
  // compile() copies the source table, so the file ID resolves after the CompileContext dies.
  CHECK(rejected.context->sources().name(rejected.diagnostics.begin()->first.file) == "main.c");
}
