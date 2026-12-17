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
#include <span>
#include <variant>
#include "core/integers.h"
#include "core/langs/c/ast/expression.hpp"

namespace pepp::tc::c {

struct InitializerElement;

// The initializers of the subobjects of an array, structure or union, with or without braces (C23 6.7.10p21). A scalar
// initialized by '{}' has an empty list (C23 6.7.10p12).
struct InitializerList {
  // At most one element per subobject, in increasing index order. The index is an array's subscript or a member's
  // position in RecordType::members(). Subobjects without an initializer are default-initialized (C23 6.7.10p20).
  // Owned by the long arena.
  std::span<const InitializerElement> elements;
};

// An expression converted to the initialized object's type, or a list (C23 6.7.10p1). A braced scalar is only its
// expression. For an array, the expression is a string literal with the initialized type (C23 6.7.10p15, p16). Its
// bytes may hold a terminating null past the bound. For an automatic structure or union, the expression has a type
// compatible with the initialized type (C23 6.7.10p14).
using Initializer = std::variant<Expression, InitializerList>;

struct InitializerElement {
  u64 index;
  Initializer value;
};

} // namespace pepp::tc::c
