/*
 * Copyright (c) 2026. Stanley Warford, Matthew McRaven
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
#pragma once
#include <expected>
#include <functional>
#include <string>
#include <vector>
#include "core/integers.h"
#include "core/langs/expr/error.hpp"
#include "core/langs/expr/tree.hpp"
#include "core/langs/expr/value.hpp"

// Values remain untyped (bits) until an operation requires a signedness (division, negation, shifts). If one operand
// has a signedness and the other is bits, the bits operand takes the signedness of its partner. Otherwise, the default
// signedness is used. C's integer promotion and arithmetic rules apply when operands have different widths or
// signedness. All arithmetic occurs mod(2^size).
namespace pepp::tc::expr {

// Evaluate integer constants
Value literal(const Integer &integer, Type default_type);
Value literal(const Character &character, Type default_type);

Type result_type(UnaryOp op, Type operand, Type default_type);
Type result_type(BinaryOp op, Type lhs, Type rhs, Type default_type);

// Compute the result of one operation. Returns an error for division by zero, signed division overflow (INT_MIN / -1),
// or a shift amount, read as unsigned, of at least the width of the promoted left operand.
std::expected<Value, NullaryError> apply(UnaryOp op, Value operand, Type default_type);
std::expected<Value, NullaryError> apply(BinaryOp op, Value lhs, Value rhs, Type default_type);

// Returns the root's entry from node_values(), or Evaluation_Empty for an empty tree.
std::expected<Value, EvaluationError> evaluate_expression(const Tree &tree, Type default_type,
                                                          const ValueOf &value_of = {},
                                                          Operators operators = Operators::C);

// The type of a symbol which is not a constant.
using TypeOf = std::function<Type(const Identifier &)>;

// Returns each node's value or error, indexed by NodeId. A node takes the error of its first failing operand, except
// that && and || discard the error of a short-circuited one.
std::vector<std::expected<Value, EvaluationError>>
node_values(const Tree &tree, Type default_type, const ValueOf &value_of = {}, Operators operators = Operators::C);
// The type of each node, indexed by NodeId. Constant symbols have their value's type, and other symbols type_of's.
std::vector<Type> node_types(const Tree &tree, Type default_type, const TypeOf &type_of,
                             const ValueOf &constant_of = {});

// Return a copy of the tree where each chain of +/-, *, &, |, or ^ has its constant operands moved before its other
// operands, so that fold_constants can compute them. For example, 4 * 6 + symbol - 5 becomes 4 * 6 - 5 + symbol. A chain
// is only reordered when all of its nodes have the same width. Parens end a chain, so strip_parens first to reassociate
// across them.
Tree reassociate_constants(const Tree &tree, Type default_type, const TypeOf &type_of, const ValueOf &constant_of = {},
                           Operators operators = Operators::C);
// Return a copy of the tree where all expressions involving constants have been pre-computed. For example, 4 * 6 +
// symbol - 5 would become 24 + symbol - 5. Newly created constants are of type FoldedConstant which record their
// computed type in addition to their bit pattern.
Tree fold_constants(const Tree &tree, Type default_type, const ValueOf &constant_of = {},
                    Operators operators = Operators::C);

// Strip parentheses, reassociate and fold constants.. For example, (4 * 6) + symbol - 5 becomes 19 + symbol.  This
// method is useful for the assembler to prove equivalence between expressions and patterns which can be relocated.
Tree simplify(const Tree &tree, Type default_type, const TypeOf &type_of, const ValueOf &constant_of = {},
              Operators operators = Operators::C);

} // namespace pepp::tc::expr
