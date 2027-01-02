/*
 * Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "core/langs/asmb/object/relocatable_value.hpp"
#include <catch.hpp>
#include <fmt/format.h>
#include <optional>
#include <string>
#include "asmb_parser.hpp"
#include "core/compile/ir_machine/line/directive.hpp"
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/symbol_table.hpp"
#include "core/langs/asmb/object/object_code_error.hpp"
#include "core/langs/asmb_riscv/parser.hpp"
#include "core/langs/expr/options.hpp"

namespace {
using namespace pepp::tc;

// Returns the value formatted as `function(add-sub+constant)`, with `.` for a location counter.
std::string render(const asmb::RelocatableValue &value) {
  const auto name = [](const pepp::core::symbol::Entry &entry) {
    return pepp::core::symbol::is_location_counter(entry) ? std::string(".") : std::string(entry.name);
  };
  std::string ret;
  if (value.add_symbol) ret = name(*value.add_symbol);
  if (value.sub_symbol) ret += "-" + name(*value.sub_symbol);
  ret += fmt::format("{:+}", value.constant.as_signed());
  return value.function ? fmt::format("{}({})", value.function->name, ret) : ret;
}
} // namespace

TEST_CASE("An operand evaluates to a relocatable value", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using enum asmb::OperandForm;
  struct Case {
    const char *expression;
    std::string expected;
    std::optional<asmb::OperandForm> form;
  };
  const std::string unrelocatable = "unrelocatable";
  const auto division_by_zero = to_string(asmb::ObjectCodeError::Expression_Invalid,
                                          expr::to_string(expr::NullaryError::Evaluation_DivisionByZero));
  const Case cases[] = {
      {"a", "a+0", Symbol},
      {"a + 3", "a+3", Symbol},
      {"((3 + a)) + (2)", "a+5", Symbol},
      {"4 - (2 - a)", "a+2", Symbol},
      {"a + k * 2", "a+10", Symbol},
      // The constant wraps at the default type's width.
      {"a + 0xFFFFFFFF", "a-1", Symbol},
      {"a - 1 - 2", "a-3", Symbol},
      {"k + 1", "+6", std::nullopt},
      {"k", "+5", std::nullopt},
      {"a - b + 8", "a-b+8", SymbolMinusSymbol},
      {"5 - a + b", "b-a+5", SymbolMinusSymbol},
      {"b + 4 - .", "b-.+4", SymbolMinusCounter},
      {"4 - (. - a)", "a-.+4", SymbolMinusCounter},
      {". - a", ".-a+0", SymbolMinusSymbol},
      {"%hi(a + 8)", "%hi(a+8)", Symbol},
      {"(%lo(3 + a))", "%lo(a+3)", Symbol},
      {"a + b", unrelocatable},
      {"a - b - c", unrelocatable},
      {"1 - a", unrelocatable},
      {"a * 2", unrelocatable},
      {"%pcrel_hi(5)", unrelocatable},
      {"%hi(a) + 1", unrelocatable},
      {"a + 0x100000000", unrelocatable},
      {"0x100000000 + a", unrelocatable},
      {"1 / z + a", division_by_zero},
  };
  for (const auto &[expression, expected, form] : cases) {
    CAPTURE(expression);
    asmb::Context ctx;
    const auto text = fmt::format(".equ k, 5\n.equ z, 0\n.word {}\n", expression);
    const auto lines = asmb_test::parse<asmb_riscv::Parser>(ctx, text);
    const auto *word = dynamic_cast<const LiteralDirective *>(lines.back());
    REQUIRE(word);
    const auto value = asmb::evaluate_as_relocatable(word->argument, ctx.symbol_table());
    if (value) {
      CHECK(render(*value) == expected);
      CHECK(value->form() == form);
    } else CHECK(asmb::evaluation_error_message(word->argument, value.error(), unrelocatable) == expected);
  }
}
