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
 *
 * Portions of this file are derived from slimcc under the MIT License.
 *
 * Copyright (c) 2019 Rui Ueyama
 * Copyright (c) 2023-2026 Hsiang-Ying Fu
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#include "core/langs/c/pp/if_expr.hpp"
#include <algorithm>
#include <expected>
#include <utility>
#include "core/langs/c/lex/constant_integer.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/span_cursor.hpp"
#include "core/langs/expr/operators.hpp"
#include "core/math/bitmanip/arithmetic.hpp"
#include "core/math/bitmanip/mask.hpp"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

// The evaluator for #if and #elif expressions, computed at the width of intmax_t.
class ConstExprEval {
public:
  ConstExprEval(CompileContext &ctx, std::span<const Token> tokens, support::SourceLocation line_end)
      : _ctx(ctx), _cursor(tokens, line_end), _width(ctx.layout().int_spec(ctx.layout().intmax_type).size) {}

  PPValue evaluate() {
    const PPValue val = parse_conditional();
    if (!_cursor.at_end()) report_at_next_token(PPNullaryError::ExtraTokensInIf);
    return val;
  }

private:
  PPValue parse_conditional();
  // Parse operators that bind at least as tightly as a minimum precedence.
  PPValue parse_binary(int min_precedence);
  PPValue parse_unary();
  PPValue parse_primary();
  PPValue apply(const Token &op, PPValue lhs, PPValue rhs);
  // Unlike the cursor's location, the next token keeps its macro expansion.
  void report_at_next_token(PPNullaryError error) {
    report_error(_ctx, {_cursor.at_end() ? SourceSite(_cursor.location()) : SourceSite(_cursor.peek()), error});
  }
  u8 width_bits() const noexcept { return _width * 8; }
  // Warn if the result of an evaluated operation is out of range (C23 6.6p4).
  void warn_on_overflow(const Token &op, const std::expected<u64, bits::IntegerError> &result) {
    if (_eval_active && !result) report_error(_ctx, {op, PPNullaryError::OverflowInIf}, Severity::Warning);
  }
  // Wrap a bit pattern to the width of intmax_t.
  PPValue wrap(u64 bits, bool is_unsigned) const noexcept {
    return {is_unsigned ? bits & bits::mask(_width) : bits::sign_extend(bits, _width), is_unsigned};
  }

  CompileContext &_ctx;
  ConstSpanCursor _cursor;
  // Width of intmax_t in bytes.
  u8 _width;
  bool _eval_active = true;
};

PPValue ConstExprEval::parse_conditional() {
  const PPValue cond = parse_binary(1);
  if (!match(_cursor, Punct::QMark)) return cond;
  const bool saved = _eval_active;
  _eval_active = saved && (cond.bits != 0);
  const PPValue then_val = parse_conditional();
  _eval_active = saved;
  if (!match(_cursor, Punct::Colon)) {
    report_at_next_token(PPNullaryError::ExpectedColonInIf);
    return then_val;
  }
  _eval_active = saved && (cond.bits == 0);
  const PPValue else_val = parse_conditional();
  _eval_active = saved;
  return wrap(cond.bits != 0 ? then_val.bits : else_val.bits, then_val.is_unsigned || else_val.is_unsigned);
}

PPValue ConstExprEval::parse_binary(int min_precedence) {
  PPValue lhs = parse_unary();
  for (auto op = expr::binary_op_of(_cursor.peek()); op && expr::precedence(*op) >= min_precedence;
       op = expr::binary_op_of(_cursor.peek())) {
    const Token &token = _cursor.advance();
    // Once the left operand of && or || decides the result, suppress errors from the right operand.
    const bool saved = _eval_active;
    if (token.is_punct(Punct::Amp2)) _eval_active = saved && lhs.bits != 0;
    else if (token.is_punct(Punct::Pipe2)) _eval_active = saved && lhs.bits == 0;
    const PPValue rhs = parse_binary(expr::precedence(*op) + 1);
    _eval_active = saved;
    lhs = apply(token, lhs, rhs);
  }
  return lhs;
}

PPValue ConstExprEval::apply(const Token &op, PPValue lhs, PPValue rhs) {
  const auto truth = [](bool value) { return PPValue{value ? 1u : 0u, false}; };
  // The usual arithmetic conversions make the result unsigned if either operand is.
  const bool is_unsigned = lhs.is_unsigned || rhs.is_unsigned;
  const auto a = static_cast<i64>(lhs.bits), b = static_cast<i64>(rhs.bits);
  switch (op.punct()) {
  case Punct::Pipe2: return truth(lhs.bits != 0 || rhs.bits != 0);
  case Punct::Amp2: return truth(lhs.bits != 0 && rhs.bits != 0);
  case Punct::Pipe: return wrap(lhs.bits | rhs.bits, is_unsigned);
  case Punct::Caret: return wrap(lhs.bits ^ rhs.bits, is_unsigned);
  case Punct::Amp: return wrap(lhs.bits & rhs.bits, is_unsigned);
  case Punct::Eq2: return truth(lhs.bits == rhs.bits);
  case Punct::BangEq: return truth(lhs.bits != rhs.bits);
  case Punct::LAngle: return truth(is_unsigned ? lhs.bits < rhs.bits : a < b);
  case Punct::LAngleEq: return truth(is_unsigned ? lhs.bits <= rhs.bits : a <= b);
  case Punct::RAngle: return truth(is_unsigned ? lhs.bits > rhs.bits : a > b);
  case Punct::RAngleEq: return truth(is_unsigned ? lhs.bits >= rhs.bits : a >= b);
  case Punct::LAngle2:
    warn_on_overflow(op, lhs.is_unsigned ? bits::shl(lhs.bits, rhs.bits, width_bits())
                                         : bits::checked_sshl(lhs.bits, rhs.bits, width_bits()));
    // Counts past the width are undefined, so yield 0 for them.
    return wrap(rhs.bits < width_bits() ? lhs.bits << rhs.bits : 0, lhs.is_unsigned);
  case Punct::RAngle2:
    warn_on_overflow(op, bits::lshr(lhs.bits, rhs.bits, width_bits()));
    if (lhs.is_unsigned) return wrap(rhs.bits < width_bits() ? lhs.bits >> rhs.bits : 0, true);
    // Clamp the count so that a signed shift past the width keeps only the sign.
    return wrap(static_cast<u64>(a >> std::min<u64>(rhs.bits, 63)), false);
  case Punct::Plus:
    if (!is_unsigned) warn_on_overflow(op, bits::checked_sadd(lhs.bits, rhs.bits, width_bits()));
    return wrap(lhs.bits + rhs.bits, is_unsigned);
  case Punct::Minus:
    if (!is_unsigned) warn_on_overflow(op, bits::checked_ssub(lhs.bits, rhs.bits, width_bits()));
    return wrap(lhs.bits - rhs.bits, is_unsigned);
  case Punct::Star:
    if (!is_unsigned) warn_on_overflow(op, bits::checked_smul(lhs.bits, rhs.bits, width_bits()));
    return wrap(lhs.bits * rhs.bits, is_unsigned);
  case Punct::Slash:
  case Punct::Percent: {
    const bool is_div = op.is_punct(Punct::Slash);
    if (rhs.bits == 0) {
      if (_eval_active)
        report_error(_ctx, {op, is_div ? PPNullaryError::DivisionByZeroInIf : PPNullaryError::ModuloByZeroInIf});
      return {0, is_unsigned};
    }
    if (is_unsigned) return wrap(is_div ? lhs.bits / rhs.bits : lhs.bits % rhs.bits, true);
    if (is_div) warn_on_overflow(op, bits::checked_sdiv(lhs.bits, rhs.bits, width_bits()));
    // Dividing the minimum intmax_t by -1 overflows, so negate in unsigned arithmetic instead.
    if (b == -1) return wrap(is_div ? 0 - lhs.bits : 0, false);
    return wrap(static_cast<u64>(is_div ? a / b : a % b), false);
  }
  default: std::unreachable();
  }
}

PPValue ConstExprEval::parse_unary() {
  if (match(_cursor, Punct::Plus)) return parse_unary();
  if (const Token *minus = match(_cursor, Punct::Minus)) {
    const PPValue val = parse_unary();
    if (!val.is_unsigned) warn_on_overflow(*minus, bits::checked_ssub(0, val.bits, width_bits()));
    return wrap(0 - val.bits, val.is_unsigned);
  }
  if (match(_cursor, Punct::BitNot)) {
    const PPValue val = parse_unary();
    return wrap(~val.bits, val.is_unsigned);
  }
  if (match(_cursor, Punct::Bang)) {
    const PPValue val = parse_unary();
    return {val.bits == 0 ? 1u : 0u, false};
  }
  return parse_primary();
}

PPValue ConstExprEval::parse_primary() {
  if (_cursor.at_end()) {
    report_at_next_token(PPNullaryError::ExpectedExpressionInIf);
    return {0, false};
  }
  if (match(_cursor, Punct::LParen)) {
    const PPValue val = parse_conditional();
    if (!match(_cursor, Punct::RParen)) report_at_next_token(PPNullaryError::ExpectedRParenInIf);
    return val;
  }
  const Token &tok = _cursor.advance();
  if (tok.is_category(Category::PPNumber)) {
    if (auto constant = parse_integer_constant(tok.text, _ctx.layout(), _ctx.options()))
      return wrap(constant->value, constant->is_unsigned());
    report_error(_ctx, {tok, PPUnaryError::InvalidIntegerInIf, tok.text});
    return {0, false};
  }
  if (tok.category == TokenCategory::CharacterConstant) {
    // Same values as outside #if (C23 6.10.1p14). A plain one is int, L'' is wchar_t, and the others are unsigned.
    const auto &layout = _ctx.layout();
    switch (tok.encoding()) {
    case LiteralEncoding::None: return {bits::sign_extend(tok.value, layout.int_spec(IntKind::Int).size), false};
    case LiteralEncoding::Wide:
      if (!DataLayout::is_signed(layout.wchar_type)) return {tok.value, true};
      return {bits::sign_extend(tok.value, layout.int_spec(layout.wchar_type).size), false};
    default: return {tok.value, true};
    }
  }
  if (tok.category == TokenCategory::Identifier) {
    // Per C23 6.10.1, true evaluates to 1; all other remaining identifiers evaluate to 0.
    if (_ctx.options().std >= LangStandard::C23 && tok.text == "true") return {1, false};
    return {0, false};
  }
  report_error(_ctx, {tok, PPUnaryError::UnexpectedTokenInIf, tok.text});
  return {0, false};
}

} // namespace

PPValue evaluate_if(CompileContext &ctx, std::span<const Token> tokens, support::SourceLocation line_end) {
  return ConstExprEval(ctx, tokens, line_end).evaluate();
}

} // namespace pepp::tc::c
