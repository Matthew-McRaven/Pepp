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
#include "core/langs/c/parse/expression.hpp"
#include "core/langs/c/parse/type_name.hpp"
#include "core/langs/c/types/integer_value.hpp"
#include "core/langs/c/types/layout.hpp"

namespace pepp::tc::c {

namespace {

// Returns the alignment required by a type operand (C23 6.7.5p6). Rejects a function or incomplete type.
u8 operand_alignment(QualifiedType type, const DataLayout &layout, const Token &keyword) {
  const auto object = object_layout(type.type, layout);
  if (!object) throw error_at(ParseErrorCode::InvalidSizeOperand, keyword);
  else return static_cast<u8>(object->align);
}

// Returns the alignment given by a constant-expression operand, which must be 0 or a power of two up to the target's
// maximum (C23 6.2.8p4, 6.7.5p3). A greater alignment is an extended one (C23 6.2.8p3), which we reject since nothing
// yet realigns a stack.
u8 operand_alignment(const Expression &expression, const DataLayout &layout, const Token &keyword) {
  const auto value = evaluate_integer_constant(expression);
  if (!value) throw to_parse_error(value.error());
  else if (is_negative(*value) || (value->bits != 0 && !std::has_single_bit(value->bits)))
    throw error_at(ParseErrorCode::AlignmentNotPowerOfTwo, keyword);
  else if (value->bits > layout.max_align) throw error_at(ParseErrorCode::AlignmentTooLarge, keyword);
  else return static_cast<u8>(value->bits);
}

} // namespace

AlignmentSpecifier parse_alignment_specifier(ParserState &parser, const Token &keyword) {
  if (starts_parenthesized_type_name(parser.tokens, parser.ctx, parser.symbols))
    return AlignmentSpecifier{keyword, parse_parenthesized_type_name(parser)};
  else
    return AlignmentSpecifier{keyword,
                              parse_parenthesized(parser.tokens, [&] { return parse_conditional_expression(parser); })};
}

u8 select_alignment(std::span<const AlignmentSpecifier> specifiers, const DataLayout &layout) {
  u8 strictest = 0;
  for (const auto &specifier : specifiers) {
    const auto alignment = std::visit(
        [&](const auto &operand) { return operand_alignment(operand, layout, specifier.keyword); }, specifier.operand);
    strictest = std::max(strictest, alignment);
  }
  return strictest;
}

} // namespace pepp::tc::c
