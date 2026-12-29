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
#include "core/langs/c/pp_ident.hpp"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/integer_value.hpp"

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
  SourceSite rbrace_site;
};

// A declaration in a compound statement or in clause-1 of a 'for' statement (C23 6.8.2p1, 6.8.5p1).
struct DeclarationStatement {
  // The objects and functions in declarator order, owned by the long arena. Empty for a declaration of neither (e.g., a
  // typedef).
  std::span<const Declaration> declarations;
  // The variably modified typedef types, in declarator order. Execution evaluates their sizes (C23 6.7.8p3).
  std::span<const TypeRef> typedef_types = {};
  // The evaluated operand of a typeof specifier (C23 6.7.2.5p4), or null. Owned by the long arena.
  const Expression *typeof_operand = nullptr;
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

// A for statement (C23 6.8.5p1).
struct ForStatement {
  // The declaration or expression statement of clause-1, owned by the long arena. Null if omitted.
  const Statement *init;
  // An rvalue of scalar type, or empty if omitted. Lower an empty one as a nonzero constant (C23 6.8.5.3p2).
  std::optional<Expression> condition;
  // Empty if omitted. It is a void expression (C23 6.8.5.3p1), so it has no conversion.
  std::optional<Expression> increment;
  // Owned by the long arena. Never null.
  const Statement *body;
};

// A switch statement (C23 6.8.4p1).
struct SwitchStatement {
  // An rvalue. The integer promotions determine its type (C23 6.8.4.2p5).
  Expression condition;
  // Owned by the long arena. Never null. Lowering adds each case and default label to the switch as it lowers the body.
  const Statement *body;
};

// A case label (C23 6.8.4.2p3).
struct CaseLabel {
  // Converted to the promoted type of the switch's controlling expression (C23 6.8.4.2p5).
  IntegerValue value;
};

// A default label (C23 6.8.4.2p3).
struct DefaultLabel {};

// The case, default or identifier label of a labeled statement (C23 6.8.1p1).
using Label = std::variant<CaseLabel, DefaultLabel, IdentID>;

// A labeled statement (C23 6.8.1p1).
struct LabeledStatement {
  Label label;
  // Owned by the long arena. Null, meaning a null statement, if a declaration, a '}' or the attributes of the next
  // block item follow the label (C23 6.8.2p2).
  const Statement *substatement;
};

// A goto statement (C23 6.8.6p1).
struct GotoStatement {
  // A label in the enclosing function (C23 6.8.6.1p1).
  IdentID label;
};

// A break statement (C23 6.8.6p1).
struct BreakStatement {};

// A continue statement (C23 6.8.6p1).
struct ContinueStatement {};

using StatementNode =
    std::variant<ReturnStatement, CompoundStatement, DeclarationStatement, ExpressionStatement, IfStatement,
                 SwitchStatement, LabeledStatement, WhileStatement, DoStatement, ForStatement, GotoStatement,
                 BreakStatement, ContinueStatement>;

struct Statement {
  // The first token after any attributes.
  SourceSite site;
  StatementNode node;
};

} // namespace pepp::tc::c
