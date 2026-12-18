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
#include "core/langs/asmb/streamer.hpp"
#include <catch.hpp>
#include <stdexcept>
#include <variant>
#include "core/arch/pepx/isa/pep10.hpp"
#include "core/compile/ir_linear/line_comment.hpp"
#include "core/compile/ir_linear/line_dot.hpp"
#include "core/compile/ir_linear/line_symbol.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/langs/asmb_pep/ir_lines.hpp"

TEST_CASE("Streamer places lines", "[scope:core][scope:core.langs][kind:unit][arch:*][!throws]") {
  using namespace pepp::tc;
  AsmbContext ctx;
  Streamer<PepInstruction> writer(ctx);

  SECTION("places a label and instructions with two source locations into default .text") {
    const auto header = ctx.sources().find_or_add("main.h");
    const auto source = ctx.sources().find_or_add("main.c");
    const support::SourceLocation first_loc{header, {support::Location{0, 0}, support::Location{0, 4}}};
    const support::SourceLocation second_loc{source, {support::Location{3, 2}, support::Location{3, 9}}};

    auto *main_sym = ctx.symbol_table()->define("main").get();
    const auto *ldwa = pep::row_of(pep::pep10::instructions, "LDWA");
    const auto *ret = pep::row_of(pep::pep10::instructions, "RET");

    writer.set_current_location(first_loc);
    writer.place_label(main_sym);
    writer.place_instruction(PepInstruction{
        .row = ldwa,
        .mode = pep::AddrMode::I,
        .operand = Immediate{.value = 5, .size = 2, .radix = Radix::SignedDecimal},
    });
    writer.set_current_location(second_loc);
    writer.place_instruction(PepInstruction{.row = ret, .mode = pep::AddrMode::Unary});

    REQUIRE(ctx.sections().size() == 1);
    const auto &[desc, lines] = ctx.sections()[0];
    CHECK(desc.name == ".text");
    CHECK(desc.flags == SectionFlags(true, true, true, false));
    CHECK(desc.section_index == SectionDescriptor::section_base_index);
    REQUIRE(lines.size() == 3);

    const auto *label_line = dynamic_cast<SymbolLine *>(lines[0]);
    const auto *ldwa_line = dynamic_cast<PepInstructionLine *>(lines[1]);
    const auto *ret_line = dynamic_cast<PepInstructionLine *>(lines[2]);
    REQUIRE((label_line && ldwa_line && ret_line));
    CHECK(label_line->symbol.entry == main_sym);
    CHECK(label_line->location == first_loc);
    CHECK(ldwa_line->instruction.row == ldwa);
    CHECK(ldwa_line->instruction.mode == pep::AddrMode::I);
    CHECK(std::get<Immediate>(ldwa_line->instruction.operand).value == 5);
    CHECK(ldwa_line->location == first_loc);
    CHECK(ret_line->instruction.row == ret);
    CHECK(ret_line->instruction.mode == pep::AddrMode::Unary);
    CHECK(ret_line->location == second_loc);
  }

  SECTION("switches sections, places directives and comments, and rejects mismatched flags") {
    const SectionFlags rw(true, true, false, false);
    const SectionFlags ro(true, false, false, false);
    writer.switch_section(".data", rw);
    writer.place_data(DotLiteral::Which::Byte2,
                      Immediate{.value = 42, .size = 2, .radix = Radix::UnsignedDecimal});
    auto *k = ctx.symbol_table()->define("k").get();
    writer.place_equate(k, Immediate{.value = 7, .size = 2, .radix = Radix::UnsignedDecimal});
    writer.switch_section(".rodata", ro);
    writer.place_comment("read only");
    writer.switch_section(".data", rw);
    writer.place_comment("back in data");

    REQUIRE(ctx.sections().size() == 2);
    CHECK(ctx.sections()[0].first.name == ".data");
    CHECK(ctx.sections()[0].first.section_index == SectionDescriptor::section_base_index);
    CHECK(ctx.sections()[1].first.name == ".rodata");
    CHECK(ctx.sections()[1].first.section_index == SectionDescriptor::section_base_index + 1);

    REQUIRE(ctx.sections()[0].second.size() == 3);
    const auto *data_line = dynamic_cast<DotLiteral *>(ctx.sections()[0].second[0]);
    const auto *equate_line = dynamic_cast<DotEquate *>(ctx.sections()[0].second[1]);
    const auto *data_comment = dynamic_cast<CommentLine *>(ctx.sections()[0].second[2]);
    REQUIRE((data_line && equate_line && data_comment));
    CHECK(data_line->which == DotLiteral::Which::Byte2);
    CHECK(data_line->argument.immediate_value() == 42);
    CHECK(equate_line->symbol.entry == k);
    CHECK(equate_line->argument.immediate_value() == 7);
    CHECK(data_comment->comment.value == "back in data");

    REQUIRE(ctx.sections()[1].second.size() == 1);
    const auto *ro_comment = dynamic_cast<CommentLine *>(ctx.sections()[1].second[0]);
    REQUIRE(ro_comment);
    CHECK(ro_comment->comment.value == "read only");

    CHECK_THROWS_AS(writer.switch_section(".data", ro), std::logic_error);
    CHECK_THROWS_AS(writer.place_label(nullptr), std::logic_error);
    CHECK_THROWS_AS(writer.place_equate(nullptr, Operand{}), std::logic_error);
  }
}
