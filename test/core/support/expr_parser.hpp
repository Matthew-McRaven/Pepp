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

#include <array>
#include <catch.hpp>
#include <expected>
#include <span>
#include <variant>
#include "core/langs/expr/parser.hpp"

namespace expr_test {

using namespace pepp::tc::expr;

// Returns the expression of a successful parse, and fails the test otherwise.
inline Parsed parsed(const ParseResult &result) {
  REQUIRE(std::holds_alternative<Parsed>(result));
  return std::get<Parsed>(result);
}

// Returns the tree of the expression starting the text, or fails the test.
inline Tree tree_of(const char *source) { return parsed(parse(source)).tree; }

inline std::expected<Value, NullaryError> twice(std::span<const Argument> x, Type) {
  const auto value = std::get<Value>(x[0]);
  return Value{value.bits * 2, value.type};
}
inline std::expected<Value, NullaryError> add(std::span<const Argument> x, Type) {
  const auto lhs = std::get<Value>(x[0]), rhs = std::get<Value>(x[1]);
  return Value{lhs.bits + rhs.bits, lhs.type};
}
inline std::expected<Value, NullaryError> defined(std::span<const Argument> x, Type default_type) {
  const bool is_defined = std::get<EvaluatedSymbol>(x[0]).state != pepp::core::symbol::DefinitionState::Undefined;
  return Value{is_defined, {default_type.bits, Signedness::Signed}};
}
inline Type first(std::span<const Type> types, Type) { return types[0]; }

inline constexpr std::array one_value{Function::Parameter::Value};
inline constexpr std::array two_values{Function::Parameter::Value, Function::Parameter::Value};
inline constexpr std::array one_symbol{Function::Parameter::Symbol};
using Category = Function::Category;
// The parser evaluates ConstEval calls. Folding evaluates ConstExpr calls and keeps NonConstExpr ones.
// %constexpr_defined is %defined as ConstExpr, to test folding a call with a Symbol parameter.
inline const std::array<Function, 6> functions{{
    {"%twice", Category::ConstExpr, one_value, twice, first},
    {"%add", Category::ConstExpr, two_values, add, first},
    {"%where", Category::NonConstExpr, one_value, nullptr, first},
    {"%defined", Category::ConstEval, one_symbol, defined, nullptr},
    {"%constexpr_defined", Category::ConstExpr, one_symbol, defined, first},
    {"%twice_now", Category::ConstEval, one_value, twice, nullptr},
}};

} // namespace expr_test
