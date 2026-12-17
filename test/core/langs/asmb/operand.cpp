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
#include <catch.hpp>
#include "core/compile/symbol/entry.hpp"
#include "core/compile/symbol/leaf_table.hpp"
#include "core/compile/symbol/value.hpp"
#include "core/langs/asmb/instruction.hpp"

TEST_CASE("Operands format and evaluate", "[scope:core][scope:core.langs][kind:unit][arch:*]") {
  using namespace pepp::tc;
  constexpr u16 pointer_size = 2;
  pepp::core::symbol::LeafTable symtab(pointer_size);

  SECTION("Immediates and symbols format as written") {
    CHECK(to_string(Immediate{.value = 0x10, .size = 1, .radix = Radix::Hexadecimal}) == "0x10");
    CHECK(to_string(Immediate{.value = static_cast<u64>(-1), .size = 1, .radix = Radix::SignedDecimal}) == "-1");
    CHECK(to_string(Immediate{.value = 'a', .size = 1, .radix = Radix::Character}) == "'a'");
    const auto target = SymbolOffset{.symbol = symtab.reference("main.0").get(), .addend = 4};
    CHECK(to_string(SymbolReference{.target = target, .size = 2}) == "main.0+4");
  }
  SECTION("An expression over an equate evaluates to a constant") {
    symtab.define("x")->value = std::make_shared<pepp::core::symbol::ConstantValue>(
        bits::MaskedBits{.byteCount = 2, .bitPattern = 3, .mask = 0xFFFF});
    expr::Tree tree;
    const auto x = tree.add(expr::Identifier{"x"});
    tree.add(expr::Binary{expr::BinaryOp::Add, x, tree.add(expr::Integer{4})});
    const Operand operand = Expression{.tree = &tree, .default_type = {16, expr::Signedness::Unsigned}, .size = 2};
    CHECK(evaluate(operand, symtab).value().bits == 7);
  }
}
