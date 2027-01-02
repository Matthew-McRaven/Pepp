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
#include <optional>
#include <variant>
#include <vector>
#include "core/langs/expr/tree.hpp"

namespace pepp::tc::expr {

// Return a copy of the current node. If the node has operands, replace the operands with f(operand) before returning
// the node.
template <typename F> Node map_operands(const Node &node, F &&f) {
  if (const auto *unary = std::get_if<Unary>(&node)) return Unary{unary->op, f(unary->operand)};
  else if (const auto *binary = std::get_if<Binary>(&node)) return Binary{binary->op, f(binary->lhs), f(binary->rhs)};
  else if (const auto *parens = std::get_if<Parens>(&node)) return Parens{f(parens->inner)};
  else if (const auto *call = std::get_if<Call>(&node)) {
    auto ret = *call;
    for (auto &argument : ret.arguments) argument = f(argument);
    return ret;
  }
  return node;
}

// Returns the ID of the node inside any parentheses.
inline NodeId skip_parens(const Tree &tree, NodeId id) {
  while (const auto *parens = std::get_if<Parens>(&tree[id])) id = parens->inner;
  return id;
}

// Call f on each of the node's operands, left to right.
template <typename F> void for_each_operand(const Node &node, F &&f) {
  if (const auto *unary = std::get_if<Unary>(&node)) f(unary->operand);
  else if (const auto *binary = std::get_if<Binary>(&node)) f(binary->lhs), f(binary->rhs);
  else if (const auto *parens = std::get_if<Parens>(&node)) f(parens->inner);
  else if (const auto *call = std::get_if<Call>(&node))
    for (const auto argument : call->arguments) f(argument);
}

// Visit the nodes reachable from the root, each before its operands, left to right. f(id, node) returns whether to visit
// the node's operands, so a node can hide operands which are not used as values.
template <typename F> void walk(const Tree &tree, F &&f) {
  const auto visit = [&](const auto &self, NodeId id) -> void {
    if (f(id, tree[id])) for_each_operand(tree[id], [&](NodeId operand) { self(self, operand); });
  };
  if (!tree.empty()) visit(visit, tree.root());
}

// Call f on each node of type T, in postorder.
template <typename T, typename F> void for_each_node(const Tree &tree, F &&f) {
  for (const auto &node : tree.nodes())
    if (const auto *n = std::get_if<T>(&node)) f(*n);
}

// An operator which is associative and commutative under wrapping arithmetic, the operator which undoes it (if any), and
// the value which leaves an operand unchanged. For example, + is undone by - and has an identity of 0.
struct AssociativeOp {
  BinaryOp op;
  std::optional<BinaryOp> inverse;
  u64 identity;

  // Returns the kinds of the nodes in a chain of this operator or its inverse.
  constexpr Kind kinds() const {
    using namespace bits;
    return inverse ? kind(op) | kind(*inverse) : kind(op);
  }
};

// An operand of a chain, and whether it is combined using the inverse operator (e.g., subtracted).
struct ChainOperand {
  NodeId id;
  bool inverted;
};

namespace detail {
inline void linearize(const Tree &tree, NodeId id, const AssociativeOp &op, bool inverted,
                      std::vector<ChainOperand> &out) {
  using namespace bits;
  id = skip_parens(tree, id);
  if (none(tree.kinds()[id] & op.kinds())) return out.push_back({id, inverted});
  const auto &binary = std::get<Binary>(tree[id]);
  linearize(tree, binary.lhs, op, inverted, out);
  linearize(tree, binary.rhs, op, inverted != (binary.op == op.inverse), out);
}
} // namespace detail

// Returns the operands of the chain rooted at a node, left to right and without Parens, as in LLVM's Reassociate. The
// inverse operator flips its right operand, so a - (b - c) gives a, inverted b, and c.
inline std::vector<ChainOperand> linearize(const Tree &tree, NodeId id, const AssociativeOp &op) {
  std::vector<ChainOperand> ret;
  detail::linearize(tree, id, op, false, ret);
  return ret;
}

} // namespace pepp::tc::expr
