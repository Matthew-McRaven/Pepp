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
#include "core/langs/c/ast/expression.hpp"
#include "core/langs/c/ast/initializer.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/initializer.hpp"
#include "core/langs/c/parse/parser_error.hpp"
#include "core/langs/c/parse/specifier_declaration.hpp"

namespace pepp::tc::c {

// An object after initialization (C23 6.7.10).
struct InitializedObject {
  // The object's type, completed by the initializer if the object is an array of unknown size (C23 6.7.10p23).
  QualifiedType type;
  Initializer initializer;
  // The named constant (C23 6.6p7) of a 'constexpr' object. Null for any other object.
  const Initializer *named_constant = nullptr;
};

// Convert the initializer to the object's type (C23 6.7.10). Callers must pass a 'constexpr' object's const-qualified
// type (C23 6.7.1p12) and its own storage duration (e.g., Automatic at block scope).
std::expected<InitializedObject, ParseError> initialize_object(const ParsedInitializer &parsed, QualifiedType type,
                                                               StorageDuration duration,
                                                               const DeclarationSpecifiers &specifiers,
                                                               CompileContext &ctx);

// Returns the unconverted expression of a scalar's initializer, with or without braces (C23 6.7.9p2, 6.7.10p12).
// Rejects '{}', a designator, a second '{' and an excess initializer.
std::expected<Expression, ParseError> scalar_initializer_expression(const ParsedInitializer &parsed);

} // namespace pepp::tc::c
