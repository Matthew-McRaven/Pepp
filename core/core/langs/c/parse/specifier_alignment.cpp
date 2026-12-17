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
#include "core/langs/c/parse/specifier_alignment.hpp"
#include <algorithm>
#include <bit>
#include "core/langs/c/ast/constant_expression.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/parse/expression_conditional.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {

// Returns the alignment required by a type operand (C23 6.7.5p6). Rejects a function or incomplete type.
std::expected<u8, ParseError> operand_alignment(QualifiedType type, const DataLayout &layout, const Token &keyword) {
  const auto object = object_layout(type.type, layout);
  if (!object) return std::unexpected(error_at(ParseErrorCode::InvalidSizeOperand, keyword));
  else return object->align;
}

// Returns the alignment given by a constant-expression operand, which must be 0 or a power of two up to the target's
// maximum (C23 6.2.8p4, 6.7.5p3). A greater alignment is an extended one (C23 6.2.8p3), which we reject since nothing
// yet realigns a stack.
std::expected<u8, ParseError> operand_alignment(const Expression &expression, const DataLayout &layout,
                                                const Token &keyword) {
  const auto value = evaluate_integer_constant(expression);
  if (!value) return std::unexpected(to_parse_error(value.error()));
  else if (is_negative(*value) || (value->bits != 0 && !std::has_single_bit(value->bits)))
    return std::unexpected(error_at(ParseErrorCode::AlignmentNotPowerOfTwo, keyword));
  else if (value->bits > layout.max_align) return std::unexpected(error_at(ParseErrorCode::AlignmentTooBig, keyword));
  else return static_cast<u8>(value->bits);
}

} // namespace

std::expected<AlignmentSpecifier, ParseError>
read_alignment_specifier(ParserTokens &tokens, CompileContext &ctx, ScopedSymbolTable &symbols, const Token &keyword) {
  if (starts_parenthesized_type_name(tokens, ctx, symbols)) {
    const auto type = read_parenthesized_type_name(tokens, ctx, symbols);
    if (!type) return std::unexpected(type.error());
    else return AlignmentSpecifier{keyword, *type};
  } else if (const auto expression =
                 read_parenthesized(tokens, [&] { return read_conditional_expression(tokens, ctx, symbols); });
             !expression)
    return std::unexpected(expression.error());
  else return AlignmentSpecifier{keyword, *expression};
}

std::expected<u8, ParseError> select_alignment(std::span<const AlignmentSpecifier> specifiers,
                                               const DataLayout &layout) {
  u8 strictest = 0;
  for (const auto &specifier : specifiers) {
    const auto alignment = std::visit(
        [&](const auto &operand) { return operand_alignment(operand, layout, specifier.keyword); }, specifier.operand);
    if (!alignment) return alignment;
    else strictest = std::max(strictest, *alignment);
  }
  return strictest;
}

} // namespace pepp::tc::c
