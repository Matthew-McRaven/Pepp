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
#include <span>
#include <variant>
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/source_site.hpp"

namespace pepp::tc::c {

struct Declaration;
struct Statement;

struct ReturnStatement {
  // The value, converted to the function's result type (C23 6.8.6.4p3). Empty for 'return;'.
  std::optional<Expression> value;
};

// A compound statement (C23 6.8.2p1).
struct CompoundStatement {
  // In source order. Owned by the long arena.
  std::span<const Statement> statements;
};

// A declaration in a compound statement (C23 6.8.2p1).
struct DeclarationStatement {
  // The objects in declarator order, owned by the long arena. Empty without an object (e.g., for a typedef).
  std::span<const Declaration> declarations;
};

// An expression or null statement (C23 6.8.3p1).
struct ExpressionStatement {
  // Empty for a null statement (C23 6.8.3p3). Execution discards the value (C23 6.8.3p2), so it has no conversion.
  std::optional<Expression> expression;
};

// An if statement (C23 6.8.4p1).
struct IfStatement {
  // An rvalue of scalar type.
  Expression condition;
  // The first substatement, owned by the long arena. Never null.
  const Statement *when_true;
  // The second substatement, owned by the long arena. Null without an 'else'.
  const Statement *when_false;
};

// A while statement (C23 6.8.5p1).
struct WhileStatement {
  // An rvalue of scalar type.
  Expression condition;
  // Owned by the long arena. Never null.
  const Statement *body;
};

// A do statement (C23 6.8.5p1).
struct DoStatement {
  // Owned by the long arena. Never null.
  const Statement *body;
  // An rvalue of scalar type.
  Expression condition;
};

// A break statement (C23 6.8.6p1).
struct BreakStatement {};

// A continue statement (C23 6.8.6p1).
struct ContinueStatement {};

using StatementNode = std::variant<ReturnStatement, CompoundStatement, DeclarationStatement, ExpressionStatement,
                                   IfStatement, WhileStatement, DoStatement, BreakStatement, ContinueStatement>;

struct Statement {
  // The first token.
  SourceSite site;
  StatementNode node;
};

} // namespace pepp::tc::c
