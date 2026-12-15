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

#include <expected>
#include <variant>
#include "core/langs/c/options.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/types/type_info.hpp"

namespace pepp::tc::c {

struct ObjectName {
  QualifiedType type;
};

struct TypedefName {
  QualifiedType type;
};

struct FunctionName {
  QualifiedType type;
};

// Associate between an ordinary identifier (C11 6.2.3) and its type in a single scope.
using OrdinaryIdentifier = std::variant<ObjectName, TypedefName, FunctionName>;

// Returns the error, if any, for redeclaring a name in one scope.
std::expected<void, ParseErrorCode> check_redeclaration(const OrdinaryIdentifier &previous,
                                                        const OrdinaryIdentifier &next, CStd standard);

} // namespace pepp::tc::c
