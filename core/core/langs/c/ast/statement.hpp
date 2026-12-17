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

struct ReturnStatement {
  // The value, converted to the function's result type (C23 6.8.6.4p3). Empty for 'return;'.
  std::optional<Expression> value;
};

using StatementNode = std::variant<ReturnStatement>;

struct Statement {
  // The first token.
  SourceSite site;
  StatementNode node;
};

// A compound statement (C23 6.8.2p1).
struct CompoundStatement {
  // In source order. Owned by the long arena.
  std::span<const Statement> statements;
};

} // namespace pepp::tc::c
