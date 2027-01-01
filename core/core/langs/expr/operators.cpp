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
#include "core/langs/expr/operators.hpp"
#include <algorithm>
#include <array>
#include <utility>
#include "core/compile/lex/punct.hpp"
#include "core/math/bitmanip/enums.hpp"

namespace pepp::tc::expr {
namespace {
using lex::Punct;

struct UnaryOpRow {
  UnaryOp op;
  Punct punct;
};

constexpr std::array unary_ops{
    UnaryOpRow{UnaryOp::Plus, Punct::Plus},
    UnaryOpRow{UnaryOp::Minus, Punct::Minus},
    UnaryOpRow{UnaryOp::BitNot, Punct::BitNot},
    UnaryOpRow{UnaryOp::LogicalNot, Punct::Bang},
};
static_assert(bits::in_enum_order(unary_ops, &UnaryOpRow::op));
static_assert(unary_ops.size() == std::to_underlying(UnaryOp::LogicalNot) + 1u);

struct BinaryOpRow {
  BinaryOp op;
  Punct punct;
  std::optional<Punct> compound_punct;
  int c_precedence;
  int gas_precedence;
};

constexpr std::array binary_ops{
    BinaryOpRow{BinaryOp::Multiply, Punct::Star, Punct::StarEq, 10, 6},
    BinaryOpRow{BinaryOp::Divide, Punct::Slash, Punct::SlashEq, 10, 6},
    BinaryOpRow{BinaryOp::Modulo, Punct::Percent, Punct::PercentEq, 10, 6},
    BinaryOpRow{BinaryOp::Add, Punct::Plus, Punct::PlusEq, 9, 4},
    BinaryOpRow{BinaryOp::Subtract, Punct::Minus, Punct::MinusEq, 9, 4},
    BinaryOpRow{BinaryOp::ShiftLeft, Punct::LAngle2, Punct::LAngle2Eq, 8, 6},
    BinaryOpRow{BinaryOp::ShiftRight, Punct::RAngle2, Punct::RAngle2Eq, 8, 6},
    BinaryOpRow{BinaryOp::Less, Punct::LAngle, std::nullopt, 7, 3},
    BinaryOpRow{BinaryOp::LessEqual, Punct::LAngleEq, std::nullopt, 7, 3},
    BinaryOpRow{BinaryOp::Greater, Punct::RAngle, std::nullopt, 7, 3},
    BinaryOpRow{BinaryOp::GreaterEqual, Punct::RAngleEq, std::nullopt, 7, 3},
    BinaryOpRow{BinaryOp::Equal, Punct::Eq2, std::nullopt, 6, 3},
    BinaryOpRow{BinaryOp::NotEqual, Punct::BangEq, std::nullopt, 6, 3},
    BinaryOpRow{BinaryOp::BitAnd, Punct::Amp, Punct::AmpEq, 5, 5},
    BinaryOpRow{BinaryOp::BitXor, Punct::Caret, Punct::CaretEq, 4, 5},
    BinaryOpRow{BinaryOp::BitOr, Punct::Pipe, Punct::PipeEq, 3, 5},
    BinaryOpRow{BinaryOp::LogicalAnd, Punct::Amp2, std::nullopt, 2, 2},
    BinaryOpRow{BinaryOp::LogicalOr, Punct::Pipe2, std::nullopt, 1, 1},
};
static_assert(bits::in_enum_order(binary_ops, &BinaryOpRow::op));
static_assert(binary_ops.size() == std::to_underlying(BinaryOp::LogicalOr) + 1u);

// Returns the operator of the row matching the token's punctuator in one column, or nullopt.
template <typename Row, std::size_t N, typename Field>
auto find_op(const std::array<Row, N> &table, Field Row::*field, const lex::TokenHeader &token) noexcept
    -> std::optional<decltype(Row::op)> {
  if (token.category != lex::TokenCategory::Punctuator) return std::nullopt;
  const auto row = std::ranges::find(table, Field{token.subcategory<Punct>()}, field);
  if (row == table.end()) return std::nullopt;
  else return row->op;
}
} // namespace

std::string_view to_string(UnaryOp op) { return lex::to_string(unary_ops[std::to_underlying(op)].punct); }

std::string_view to_string(BinaryOp op) { return lex::to_string(binary_ops[std::to_underlying(op)].punct); }

std::optional<UnaryOp> unary_op_of(const lex::TokenHeader &token) noexcept {
  return find_op(unary_ops, &UnaryOpRow::punct, token);
}

std::optional<BinaryOp> binary_op_of(const lex::TokenHeader &token) noexcept {
  return find_op(binary_ops, &BinaryOpRow::punct, token);
}

std::optional<BinaryOp> compound_op_of(const lex::TokenHeader &token) noexcept {
  return find_op(binary_ops, &BinaryOpRow::compound_punct, token);
}

int precedence(BinaryOp op, Operators operators) {
  const auto &row = binary_ops[std::to_underlying(op)];
  return operators == Operators::Gas ? row.gas_precedence : row.c_precedence;
}

bool is_equality_op(BinaryOp op) noexcept { return op == BinaryOp::Equal || op == BinaryOp::NotEqual; }

bool is_comparison_op(BinaryOp op) noexcept {
  using enum BinaryOp;
  return op == Less || op == LessEqual || op == Greater || op == GreaterEqual || is_equality_op(op);
}

bool is_logical_op(BinaryOp op) noexcept { return op == BinaryOp::LogicalAnd || op == BinaryOp::LogicalOr; }

bool short_circuits(BinaryOp op, bool lhs_is_nonzero) noexcept {
  return (op == BinaryOp::LogicalAnd && !lhs_is_nonzero) || (op == BinaryOp::LogicalOr && lhs_is_nonzero);
}

} // namespace pepp::tc::expr
