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

#include "core/compile/ir_tac/fold_constants.hpp"
#include <catch/catch.hpp>

using namespace pepp::tc::tac;

namespace {

// Folds two constants in i16. Returns the result if it is a T, otherwise nullopt.
template <class T> std::optional<T> fold_to(const Operation &operation, const Con &lhs, const Con &rhs) {
  const std::optional<Con> folded = fold_constants(operation, ValueClass::I16, lhs, rhs);
  const T *value = folded ? std::get_if<T>(&folded->value) : nullptr;
  return value ? std::optional{*value} : std::nullopt;
}

} // namespace

TEST_CASE("IL constant folding", "[scope:core][scope:core.compile][kind:unit][arch:*]") {
  const pepp::bts::StringID symbol{1}, other{2};
  const Con address{SymbolAddress{symbol, 8}}, zero{i64{0}}, one{i64{1}}, two{i64{2}}, minimum{i64{-32768}};

  CHECK(fold_to<SymbolAddress>(Opcode::Add, address, two) == SymbolAddress{symbol, 10});
  CHECK(fold_to<SymbolAddress>(Opcode::Add, two, address) == SymbolAddress{symbol, 10});
  CHECK(fold_to<SymbolAddress>(Opcode::Sub, address, two) == SymbolAddress{symbol, 6});
  CHECK(fold_to<i64>(Opcode::Sub, address, Con{SymbolAddress{symbol, 10}}) == -2);
  CHECK(!fold_constants(Opcode::Add, ValueClass::I16, address, address));
  CHECK(!fold_constants(Opcode::Sub, ValueClass::I16, address, Con{SymbolAddress{other, 0}}));
  CHECK(!fold_constants(Opcode::Sub, ValueClass::I16, two, address));
  CHECK(!fold_constants({Opcode::Ext, {Encoding::Unsigned, 16}}, ValueClass::I32, address, zero));

  CHECK(fold_to<i64>(Opcode::Add, Con{i64{32767}}, one) == -32768);
  CHECK(!fold_constants(Opcode::Div, ValueClass::I16, one, zero));
  CHECK(!fold_constants(Opcode::Div, ValueClass::I16, minimum, Con{i64{-1}}));
  CHECK(!fold_constants(Opcode::Div, ValueClass::I16, minimum, Con{i64{65535}}));
  CHECK(!fold_constants(Opcode::Add, ValueClass::I16, Con{Undefined{}}, one));
  CHECK(!fold_constants(Opcode::Bitcast, ValueClass::F32, one, zero));
}
