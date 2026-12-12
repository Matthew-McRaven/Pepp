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
#include <utility>
#include "core/langs/c/lex/int_literal.hpp"
#include "core/langs/c/pp/token_util.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

using lex::TokenCategory;

// An intmax_t or uintmax_t value, sign- or zero-extended to 64 bits.
struct PPValue {
  u64 bits = 0;
  bool is_unsigned = false;
};

struct BinaryOperator {
  Punct punct;
  // A larger value binds tighter.
  u8 precedence;
};

constexpr BinaryOperator binary_operators[] = {
    {Punct::Pipe2, 1},    {Punct::Amp2, 2},     {Punct::Pipe, 3},   {Punct::Caret, 4},    {Punct::Amp, 5},
    {Punct::Eq2, 6},      {Punct::BangEq, 6},   {Punct::LAngle, 7}, {Punct::LAngleEq, 7}, {Punct::RAngle, 7},
    {Punct::RAngleEq, 7}, {Punct::LAngle2, 8},  {Punct::RAngle2, 8}, {Punct::Plus, 9},    {Punct::Minus, 9},
    {Punct::Star, 10},    {Punct::Slash, 10},   {Punct::Percent, 10},
};

// Returns the precedence of a token used as a binary operator, or 0 if it is not one.
u8 binary_precedence(const Token *tok) noexcept {
  if (!tok || tok->category != TokenCategory::Punct) return 0;
  for (const auto &op : binary_operators)
    if (op.punct == tok->punct()) return op.precedence;
  return 0;
}

// The evaluator for #if and #elif expressions, computed at the width of intmax_t.
class ConstExprEval {
public:
  ConstExprEval(CompileContext &ctx, std::span<const Token> tokens)
      : _ctx(ctx), _tokens(tokens), _cur(&token_at(tokens, 0)),
        _width(ctx.layout().int_spec(ctx.layout().intmax_type).size) {}

  i64 evaluate() {
    const PPValue val = parse_conditional();
    if (_cur && !_cur->is_eof())
      _ctx.report(_cur->location, Severity::Error, "extra tokens in #if expression");
    return static_cast<i64>(val.bits);
  }

private:
  PPValue parse_conditional();
  // Parse operators that bind at least as tightly as a minimum precedence.
  PPValue parse_binary(u8 min_precedence);
  PPValue parse_unary();
  PPValue parse_primary();
  PPValue apply(const Token *op, PPValue lhs, PPValue rhs);
  // Wrap a bit pattern to the width of intmax_t.
  PPValue wrap(u64 bits, bool is_unsigned) const noexcept {
    return {is_unsigned ? bits & bits::mask(_width) : bits::sign_extend(bits, _width), is_unsigned};
  }

  bool consume(Punct p) noexcept {
    if (_cur && _cur->is_punct(p)) {
      advance();
      return true;
    }
    return false;
  }

  // Advance to the next token, which is Eof past the end of the expression.
  void advance() noexcept { _cur = &token_at(_tokens, ++_pos); }

  CompileContext &_ctx;
  std::span<const Token> _tokens;
  std::size_t _pos = 0;
  const Token *_cur;
  // Width of intmax_t in bytes.
  u8 _width;
  bool _eval_active = true;
};

PPValue ConstExprEval::parse_conditional() {
  const PPValue cond = parse_binary(1);
  if (!consume(Punct::QMark)) return cond;
  const bool saved = _eval_active;
  _eval_active = saved && (cond.bits != 0);
  const PPValue then_val = parse_conditional();
  _eval_active = saved;
  if (!consume(Punct::Colon)) {
    if (_cur) _ctx.report(_cur->location, Severity::Error, "expected ':' in #if ternary expression");
    return then_val;
  }
  _eval_active = saved && (cond.bits == 0);
  const PPValue else_val = parse_conditional();
  _eval_active = saved;
  return wrap(cond.bits != 0 ? then_val.bits : else_val.bits, then_val.is_unsigned || else_val.is_unsigned);
}

PPValue ConstExprEval::parse_binary(u8 min_precedence) {
  PPValue lhs = parse_unary();
  for (;;) {
    const Token *op = _cur;
    const u8 precedence = binary_precedence(op);
    if (precedence == 0 || precedence < min_precedence) return lhs;
    advance();
    // Once the left operand of && or || decides the result, suppress errors from the right operand.
    const bool saved = _eval_active;
    if (op->is_punct(Punct::Amp2)) _eval_active = saved && lhs.bits != 0;
    else if (op->is_punct(Punct::Pipe2)) _eval_active = saved && lhs.bits == 0;
    const PPValue rhs = parse_binary(static_cast<u8>(precedence + 1));
    _eval_active = saved;
    lhs = apply(op, lhs, rhs);
  }
}

PPValue ConstExprEval::apply(const Token *op, PPValue lhs, PPValue rhs) {
  const auto truth = [](bool value) { return PPValue{value ? 1u : 0u, false}; };
  // The usual arithmetic conversions make the result unsigned if either operand is.
  const bool is_unsigned = lhs.is_unsigned || rhs.is_unsigned;
  const auto a = static_cast<i64>(lhs.bits), b = static_cast<i64>(rhs.bits);
  const u64 width_bits = u64{_width} * 8;
  switch (op->punct()) {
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
  // Counts past the width are undefined, so a left shift yields 0 instead of shifting.
  case Punct::LAngle2: return wrap(rhs.bits < width_bits ? lhs.bits << rhs.bits : 0, lhs.is_unsigned);
  case Punct::RAngle2:
    if (lhs.is_unsigned) return wrap(rhs.bits < width_bits ? lhs.bits >> rhs.bits : 0, true);
    // Clamp the count so that a signed shift past the width keeps only the sign.
    return wrap(static_cast<u64>(a >> std::min<u64>(rhs.bits, 63)), false);
  case Punct::Plus: return wrap(lhs.bits + rhs.bits, is_unsigned);
  case Punct::Minus: return wrap(lhs.bits - rhs.bits, is_unsigned);
  case Punct::Star: return wrap(lhs.bits * rhs.bits, is_unsigned);
  case Punct::Slash:
  case Punct::Percent: {
    const bool is_div = op->is_punct(Punct::Slash);
    if (rhs.bits == 0) {
      if (_eval_active)
        _ctx.report(op->location, Severity::Error,
                    is_div ? "division by zero in #if expression" : "modulo by zero in #if expression");
      return {0, is_unsigned};
    }
    if (is_unsigned) return wrap(is_div ? lhs.bits / rhs.bits : lhs.bits % rhs.bits, true);
    // Dividing the minimum intmax_t by -1 overflows, so negate in unsigned arithmetic instead.
    if (b == -1) return wrap(is_div ? 0 - lhs.bits : 0, false);
    return wrap(static_cast<u64>(is_div ? a / b : a % b), false);
  }
  default: std::unreachable();
  }
}

PPValue ConstExprEval::parse_unary() {
  if (consume(Punct::Plus)) return parse_unary();
  if (consume(Punct::Minus)) {
    const PPValue val = parse_unary();
    return wrap(0 - val.bits, val.is_unsigned);
  }
  if (consume(Punct::BitNot)) {
    const PPValue val = parse_unary();
    return wrap(~val.bits, val.is_unsigned);
  }
  if (consume(Punct::Bang)) {
    const PPValue val = parse_unary();
    return {val.bits == 0 ? 1u : 0u, false};
  }
  return parse_primary();
}

PPValue ConstExprEval::parse_primary() {
  if (!_cur || _cur->is_eof()) {
    if (_cur) _ctx.report(_cur->location, Severity::Error, "expected expression in #if");
    return {0, false};
  }
  if (consume(Punct::LParen)) {
    const PPValue val = parse_conditional();
    if (!consume(Punct::RParen) && _cur) _ctx.report(_cur->location, Severity::Error, "expected ')' in #if expression");
    return val;
  }
  if (_cur->is_category(CCategory::PPNum)) {
    const Token *tok = _cur;
    advance();
    if (auto lit = parse_int_literal(tok->text, _ctx.layout(), _ctx.options()))
      return wrap(lit->value, lit->is_unsigned());
    _ctx.report(tok->location, Severity::Error, fmt::format("invalid integer constant '{}' in #if", tok->text));
    return {0, false};
  }
  if (_cur->category == TokenCategory::Char) {
    const Token *tok = _cur;
    advance();
    // A plain constant has type int, and L'' has type wchar_t. The others have unsigned types.
    const auto &layout = _ctx.layout();
    switch (tok->encoding()) {
    case LiteralEncoding::None: return {bits::sign_extend(tok->value, layout.int_spec(IntKind::Int).size), false};
    case LiteralEncoding::Wide:
      if (!DataLayout::is_signed(layout.wchar_type)) return {tok->value, true};
      return {bits::sign_extend(tok->value, layout.int_spec(layout.wchar_type).size), false};
    default: return {tok->value, true};
    }
  }
  if (_cur->category == TokenCategory::Ident) {
    const Token *tok = _cur;
    advance();
    // Per C23 6.10.1, true evaluates to 1; all other remaining identifiers evaluate to 0.
    if (_ctx.options().std >= CStd::C23 && tok->text == "true") return {1, false};
    return {0, false};
  }
  _ctx.report(_cur->location, Severity::Error, fmt::format("unexpected token '{}' in #if", _cur->text));
  advance();
  return {0, false};
}

} // namespace

i64 evaluate_if(CompileContext &ctx, std::span<const Token> tokens) { return ConstExprEval(ctx, tokens).evaluate(); }

} // namespace pepp::tc::c
