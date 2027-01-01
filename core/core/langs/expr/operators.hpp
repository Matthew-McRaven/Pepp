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
#include <optional>
#include <string_view>
#include "core/compile/lex/token_header.hpp"
#include "core/integers.h"

// C's arithmetic, bitwise, comparison and logical operators, shared by the assembly, linker script and C front ends.
namespace pepp::tc::expr {

enum class UnaryOp : u8 {
  Plus,
  Minus,
  BitNot,
  LogicalNot,
};

enum class BinaryOp : u8 {
  Multiply,
  Divide,
  Modulo,
  Add,
  Subtract,
  ShiftLeft,
  ShiftRight,
  Less,
  LessEqual,
  Greater,
  GreaterEqual,
  Equal,
  NotEqual,
  BitAnd,
  BitXor,
  BitOr,
  LogicalAnd,
  LogicalOr,
};

// Binary operator rules of C or GNU as. Their precedence differs, and a true comparison is 1 in C but -1 in GNU as.
enum class Operators : u8 { C, Gas };

std::string_view to_string(UnaryOp op);
std::string_view to_string(BinaryOp op);

// Returns the unary operator of a token (e.g., '~'), or nullopt for any other token.
std::optional<UnaryOp> unary_op_of(const lex::TokenHeader &token) noexcept;
// Returns the binary operator of a token (e.g., '<<'), or nullopt for any other token.
std::optional<BinaryOp> binary_op_of(const lex::TokenHeader &token) noexcept;
// Returns the operator applied by a compound assignment (e.g., '+' for '+='), or nullopt for any other token.
std::optional<BinaryOp> compound_op_of(const lex::TokenHeader &token) noexcept;

// Returns the precedence of a left-associative operator. Higher numbers bind more tightly.
int precedence(BinaryOp op, Operators operators = Operators::C);
// Returns true for '==' and '!='.
bool is_equality_op(BinaryOp op) noexcept;
// Returns true for a relational or equality operator.
bool is_comparison_op(BinaryOp op) noexcept;
// Returns true for '&&' and '||'.
bool is_logical_op(BinaryOp op) noexcept;
// Returns true if the left operand of '&&' or '||' decides the result, so the right operand is not evaluated (C23
// 6.5.13p4, 6.5.14p4).
bool short_circuits(BinaryOp op, bool lhs_is_nonzero) noexcept;

} // namespace pepp::tc::expr
