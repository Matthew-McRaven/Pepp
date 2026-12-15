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

#include <variant>
#include "core/langs/c/lex/literal_int.hpp"
#include "core/langs/c/parse/type_derivation.hpp"

namespace pepp::tc::c {

namespace {

// Returns the element count, or nullopt for empty brackets. A bound must be a positive integer (C23 6.7.6.2p1).
std::expected<std::optional<u64>, ParseError> read_bound(const std::optional<Token> &bound, const CompileContext &ctx) {
  if (!bound) return std::nullopt;
  else if (const auto literal = parse_int_literal(bound->text, ctx.layout(), ctx.options());
           !literal || literal->value == 0)
    return std::unexpected(ParseError{ParseErrorCode::InvalidArrayBound, *bound});
  else return literal->value;
}

// Returns an array of the element type. Rejects an invalid bound or an incomplete element (C23 6.7.6.2p1).
std::expected<QualifiedType, ParseError> derive_array(QualifiedType element, const ArrayOperation &array,
                                                      CompileContext &ctx) {
  if (const auto count = read_bound(array.bound, ctx); !count) return std::unexpected(count.error());
  else if (const auto type = ctx.types().array_of(element, *count); !type)
    return std::unexpected(ParseError{ParseErrorCode::IncompleteElement, array.site});
  else return QualifiedType{*type, {}};
}

} // namespace

std::expected<QualifiedType, ParseError>
derive_type(QualifiedType base, std::span<const DeclaratorOperation> operations, CompileContext &ctx) {
  std::expected<QualifiedType, ParseError> type = base;
  for (auto operation = operations.rbegin(); type && operation != operations.rend(); ++operation) {
    if (const auto *pointer = std::get_if<PointerOperation>(&*operation))
      type = QualifiedType{ctx.types().pointer_to(*type), pointer->qualifiers};
    else type = derive_array(*type, std::get<ArrayOperation>(*operation), ctx);
  }
  return type;
}

} // namespace pepp::tc::c
