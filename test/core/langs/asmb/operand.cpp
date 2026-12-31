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
#include <array>
#include <catch.hpp>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb/instruction.hpp"
#include "core/langs/expr/parser.hpp"

namespace {
pepp::tc::expr::Tree tree_of(const char *source) {
  auto result = pepp::tc::expr::parse(source);
  REQUIRE(std::holds_alternative<pepp::tc::expr::Parsed>(result));
  return std::get<pepp::tc::expr::Parsed>(std::move(result)).tree;
}
} // namespace

TEST_CASE("Operands format and evaluate", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  constexpr u16 pointer_size = 2;
  pepp::core::symbol::LeafTable symtab(pointer_size);

  SECTION("Immediates and symbols format as written") {
    CHECK(to_string(asmb::Immediate{.value = 0x10, .size = 1, .format = asmb::LiteralFormat::Hexadecimal}) == "0x10");
    CHECK(to_string(asmb::Immediate{
              .value = static_cast<u64>(-1), .size = 1, .format = asmb::LiteralFormat::SignedDecimal}) == "-1");
    CHECK(to_string(asmb::Immediate{.value = 'a', .size = 1, .format = asmb::LiteralFormat::Character}) == "'a'");
    const auto target = asmb::SymbolOffset{.symbol = symtab.reference("main.0").get(), .addend = 4};
    CHECK(to_string(asmb::SymbolReference{.target = target, .size = 2}) == "main.0+4");
    CHECK(to_string(asmb::Operand{}) == "");
    CHECK(serialized_size(asmb::Operand{}) == 0);
  }
  SECTION("An expression over an equate evaluates to a constant") {
    symtab.define("x")->value = std::make_shared<pepp::core::symbol::ConstantValue>(
        bits::MaskedBits{.byteCount = 2, .bitPattern = 3, .mask = 0xFFFF});
    expr::Tree tree;
    const auto x = tree.add(expr::Identifier{"x"});
    tree.add(expr::Binary{expr::BinaryOp::Add, x, tree.add(expr::Integer{4})});
    const asmb::Operand operand =
        asmb::Expression{.tree = &tree, .default_type = {16, expr::Signedness::Unsigned}, .size = 2};
    CHECK(evaluate(operand, symtab).value().bits == 7);
  }
  SECTION("An immediate serializes at its size") {
    CHECK(serialized_size(asmb::Immediate{.value = 0, .size = 0}) == 0);
    CHECK(serialized_size(asmb::Immediate{.value = 0, .size = 4}) == 4);
  }
  SECTION("An expression serializes at its size, with a minimum set by its signed value") {
    symtab.reference("l")->value =
        std::make_shared<pepp::core::symbol::LocationValue>(1, 2, 0, 0, pepp::core::symbol::Type::Object);
    const auto tree = tree_of("(l - 1) * 2");
    const asmb::Operand operand =
        asmb::Expression{.tree = &tree, .default_type = {16, expr::Signedness::Unsigned}, .size = 2};
    CHECK(to_string(operand) == "(l - 1) * 2");
    CHECK(value_as<u16>(operand, symtab) == 0xFFFE);
    // 0xFFFE fits in one byte when read as signed.
    CHECK(minimum_size(operand, symtab) == 1);
    std::array<u8, 2> bytes{};
    CHECK(serialize(operand, symtab, bytes) == 2);
    CHECK(bytes == std::array<u8, 2>{0xFF, 0xFE});
  }
  SECTION("An expression that fails to evaluate serializes as zero, and an undefined symbol reads as 0") {
    constexpr expr::Type unsigned16{16, expr::Signedness::Unsigned};
    const auto division = tree_of("1 / 0");
    const asmb::Operand by_zero = asmb::Expression{.tree = &division, .default_type = unsigned16, .size = 2};
    CHECK(!evaluate(by_zero, symtab).has_value());
    CHECK(value_as<u16>(by_zero, symtab) == 0);
    CHECK(minimum_size(by_zero, symtab) == 2);
    std::array<u8, 2> zeros{0xFF, 0xFF};
    CHECK(serialize(by_zero, symtab, zeros) == 2);
    CHECK(zeros == std::array<u8, 2>{0, 0});

    (void)symtab.reference("u");
    const auto undefined = tree_of("u - 2");
    const auto value = evaluate(asmb::Expression{.tree = &undefined, .default_type = unsigned16, .size = 2}, symtab);
    CHECK(value.value() == expr::Value{0xFFFE, unsigned16});
  }
}
