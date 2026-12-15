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
#include <variant>
#include "core/integers.h"
#include "core/langs/c/source_site.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

struct IntegerConstant {
  u64 value;
};

using ExpressionNode = std::variant<IntegerConstant>;

// An expression is an lvalue if it potentially designates an object (C23 6.3.2.1p1), otherwise an rvalue.
enum class ValueCategory : u8 { RValue, LValue };

struct Expression {
  QualifiedType type;
  ValueCategory category;
  SourceSite site;
  ExpressionNode node;
};

} // namespace pepp::tc::c
