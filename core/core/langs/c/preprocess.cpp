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

#include "core/langs/c/preprocess.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>
#include "fmt/format.h"

namespace pepp::tc::c {
namespace {

constexpr u32 MAX_INCLUDE_DEPTH = 200;

using lex::TokenCategory;

bool is_hash(const Token *tok) noexcept { return tok && tok->at_bol() && tok->is_punct(Punct::Hash); }

bool is_ident(const Token *tok, std::string_view name) noexcept {
  return tok && tok->category == TokenCategory::Ident && tok->text == name;
}

std::string_view copy_to_arena(bts::ObjectArena &arena, std::string_view text) {
  auto *mem = static_cast<char *>(arena.allocate(text.size() + 1, 1));
  if (!text.empty()) std::memcpy(mem, text.data(), text.size());
  mem[text.size()] = '\0';
  return {mem, text.size()};
}

std::string quote_string(std::string_view raw) {
  std::string out;
  out.reserve(raw.size() + 2);
  out.push_back('"');
  for (char c : raw) {
    if (c == '\\' || c == '"') out.push_back('\\');
    out.push_back(c);
  }
  out.push_back('"');
  return out;
}

std::string join_tokens(const Token *tok) {
  std::string out;
  for (const Token *t = tok; t && t->category != TokenCategory::Eof; t = t->next) {
    if (!out.empty() && t->has_space()) out.push_back(' ');
    out.append(t->text);
  }
  return out;
}

Token *append_lists(Token *head, Token *tail) noexcept {
  if (!head || head->category == TokenCategory::Eof) return tail;
  Token *cur = head;
  while (cur->next && cur->next->category != TokenCategory::Eof) cur = cur->next;
  cur->next = tail;
  return head;
}

std::string_view int_kind_name(IntKind kind) noexcept {
  switch (kind) {
  case IntKind::SChar: return "signed char";
  case IntKind::UChar: return "unsigned char";
  case IntKind::Short: return "short int";
  case IntKind::UShort: return "short unsigned int";
  case IntKind::Int: return "int";
  case IntKind::UInt: return "unsigned int";
  case IntKind::Long: return "long int";
  case IntKind::ULong: return "long unsigned int";
  case IntKind::LLong: return "long long int";
  case IntKind::ULLong: return "long long unsigned int";
  }
  return "int";
}

struct PPValue {
  u64 bits = 0;
  bool is_unsigned = false;
};

// Evaluator for #if and #elif 64-bit integer constant expressions.
class ConstExprEval {
public:
  ConstExprEval(CompileContext &ctx, const Token *head) : _ctx(ctx), _cur(head) {}

  i64 evaluate() {
    const PPValue val = parse_conditional();
    if (_cur && _cur->category != TokenCategory::Eof)
      _ctx.report(_cur->location, Severity::Error, "extra tokens in #if expression");
    return static_cast<i64>(val.bits);
  }

private:
  PPValue parse_conditional();
  PPValue parse_logor();
  PPValue parse_logand();
  PPValue parse_bitor();
  PPValue parse_bitxor();
  PPValue parse_bitand();
  PPValue parse_equality();
  PPValue parse_relational();
  PPValue parse_shift();
  PPValue parse_add();
  PPValue parse_mul();
  PPValue parse_unary();
  PPValue parse_primary();

  bool consume(Punct p) noexcept {
    if (_cur && _cur->is_punct(p)) {
      _cur = _cur->next;
      return true;
    }
    return false;
  }

  CompileContext &_ctx;
  const Token *_cur;
  bool _eval_active = true;
};

PPValue ConstExprEval::parse_conditional() {
  const PPValue cond = parse_logor();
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
  const bool is_u = then_val.is_unsigned || else_val.is_unsigned;
  return {cond.bits != 0 ? then_val.bits : else_val.bits, is_u};
}

PPValue ConstExprEval::parse_logor() {
  PPValue lhs = parse_logand();
  while (consume(Punct::Pipe2)) {
    const bool saved = _eval_active;
    _eval_active = saved && (lhs.bits == 0);
    const PPValue rhs = parse_logand();
    _eval_active = saved;
    lhs = {(lhs.bits != 0 || rhs.bits != 0) ? 1u : 0u, false};
  }
  return lhs;
}

PPValue ConstExprEval::parse_logand() {
  PPValue lhs = parse_bitor();
  while (consume(Punct::Amp2)) {
    const bool saved = _eval_active;
    _eval_active = saved && (lhs.bits != 0);
    const PPValue rhs = parse_bitor();
    _eval_active = saved;
    lhs = {(lhs.bits != 0 && rhs.bits != 0) ? 1u : 0u, false};
  }
  return lhs;
}

PPValue ConstExprEval::parse_bitor() {
  PPValue lhs = parse_bitxor();
  while (consume(Punct::Pipe)) {
    const PPValue rhs = parse_bitxor();
    lhs = {lhs.bits | rhs.bits, lhs.is_unsigned || rhs.is_unsigned};
  }
  return lhs;
}

PPValue ConstExprEval::parse_bitxor() {
  PPValue lhs = parse_bitand();
  while (consume(Punct::Caret)) {
    const PPValue rhs = parse_bitand();
    lhs = {lhs.bits ^ rhs.bits, lhs.is_unsigned || rhs.is_unsigned};
  }
  return lhs;
}

PPValue ConstExprEval::parse_bitand() {
  PPValue lhs = parse_equality();
  while (consume(Punct::Amp)) {
    const PPValue rhs = parse_equality();
    lhs = {lhs.bits & rhs.bits, lhs.is_unsigned || rhs.is_unsigned};
  }
  return lhs;
}

PPValue ConstExprEval::parse_equality() {
  PPValue lhs = parse_relational();
  for (;;) {
    if (consume(Punct::Eq2)) {
      const PPValue rhs = parse_relational();
      lhs = {lhs.bits == rhs.bits ? 1u : 0u, false};
    } else if (consume(Punct::BangEq)) {
      const PPValue rhs = parse_relational();
      lhs = {lhs.bits != rhs.bits ? 1u : 0u, false};
    } else {
      return lhs;
    }
  }
}

PPValue ConstExprEval::parse_relational() {
  PPValue lhs = parse_shift();
  for (;;) {
    const bool is_lt = consume(Punct::LAngle);
    const bool is_le = !is_lt && consume(Punct::LAngleEq);
    const bool is_gt = !is_lt && !is_le && consume(Punct::RAngle);
    const bool is_ge = !is_lt && !is_le && !is_gt && consume(Punct::RAngleEq);
    if (!is_lt && !is_le && !is_gt && !is_ge) return lhs;
    const PPValue rhs = parse_shift();
    const bool is_u = lhs.is_unsigned || rhs.is_unsigned;
    bool res = false;
    if (is_u) {
      if (is_lt) res = lhs.bits < rhs.bits;
      else if (is_le) res = lhs.bits <= rhs.bits;
      else if (is_gt) res = lhs.bits > rhs.bits;
      else res = lhs.bits >= rhs.bits;
    } else {
      const auto a = static_cast<i64>(lhs.bits);
      const auto b = static_cast<i64>(rhs.bits);
      if (is_lt) res = a < b;
      else if (is_le) res = a <= b;
      else if (is_gt) res = a > b;
      else res = a >= b;
    }
    lhs = {res ? 1u : 0u, false};
  }
}

PPValue ConstExprEval::parse_shift() {
  PPValue lhs = parse_add();
  for (;;) {
    if (consume(Punct::LAngle2)) {
      const PPValue rhs = parse_add();
      lhs.bits = (rhs.bits < 64) ? (lhs.bits << rhs.bits) : 0;
    } else if (consume(Punct::RAngle2)) {
      const PPValue rhs = parse_add();
      if (rhs.bits >= 64) lhs.bits = (!lhs.is_unsigned && static_cast<i64>(lhs.bits) < 0) ? ~u64{0} : 0;
      else if (lhs.is_unsigned) lhs.bits >>= rhs.bits;
      else lhs.bits = static_cast<u64>(static_cast<i64>(lhs.bits) >> rhs.bits);
    } else {
      return lhs;
    }
  }
}

PPValue ConstExprEval::parse_add() {
  PPValue lhs = parse_mul();
  for (;;) {
    if (consume(Punct::Plus)) {
      const PPValue rhs = parse_mul();
      lhs = {lhs.bits + rhs.bits, lhs.is_unsigned || rhs.is_unsigned};
    } else if (consume(Punct::Minus)) {
      const PPValue rhs = parse_mul();
      lhs = {lhs.bits - rhs.bits, lhs.is_unsigned || rhs.is_unsigned};
    } else {
      return lhs;
    }
  }
}

PPValue ConstExprEval::parse_mul() {
  PPValue lhs = parse_unary();
  for (;;) {
    const Token *op_tok = _cur;
    if (consume(Punct::Star)) {
      const PPValue rhs = parse_unary();
      lhs = {lhs.bits * rhs.bits, lhs.is_unsigned || rhs.is_unsigned};
    } else if (consume(Punct::Slash)) {
      const PPValue rhs = parse_unary();
      const bool is_u = lhs.is_unsigned || rhs.is_unsigned;
      if (rhs.bits == 0) {
        if (_eval_active) _ctx.report(op_tok->location, Severity::Error, "division by zero in #if expression");
        lhs = {0, is_u};
      } else if (is_u) {
        lhs = {lhs.bits / rhs.bits, true};
      } else {
        constexpr i64 kMin = std::numeric_limits<i64>::min();
        const auto a = static_cast<i64>(lhs.bits);
        const auto b = static_cast<i64>(rhs.bits);
        lhs = {(a == kMin && b == -1) ? static_cast<u64>(kMin) : static_cast<u64>(a / b), false};
      }
    } else if (consume(Punct::Percent)) {
      const PPValue rhs = parse_unary();
      const bool is_u = lhs.is_unsigned || rhs.is_unsigned;
      if (rhs.bits == 0) {
        if (_eval_active) _ctx.report(op_tok->location, Severity::Error, "modulo by zero in #if expression");
        lhs = {0, is_u};
      } else if (is_u) {
        lhs = {lhs.bits % rhs.bits, true};
      } else {
        constexpr i64 kMin = std::numeric_limits<i64>::min();
        const auto a = static_cast<i64>(lhs.bits);
        const auto b = static_cast<i64>(rhs.bits);
        lhs = {(a == kMin && b == -1) ? 0 : static_cast<u64>(a % b), false};
      }
    } else {
      return lhs;
    }
  }
}

PPValue ConstExprEval::parse_unary() {
  if (consume(Punct::Plus)) return parse_unary();
  if (consume(Punct::Minus)) {
    const PPValue val = parse_unary();
    return {~val.bits + 1, val.is_unsigned};
  }
  if (consume(Punct::BitNot)) {
    const PPValue val = parse_unary();
    return {~val.bits, val.is_unsigned};
  }
  if (consume(Punct::Bang)) {
    const PPValue val = parse_unary();
    return {val.bits == 0 ? 1u : 0u, false};
  }
  return parse_primary();
}

PPValue ConstExprEval::parse_primary() {
  if (!_cur || _cur->category == TokenCategory::Eof) {
    if (_cur) _ctx.report(_cur->location, Severity::Error, "expected expression in #if");
    return {0, false};
  }
  if (consume(Punct::LParen)) {
    const PPValue val = parse_conditional();
    if (!consume(Punct::RParen)) _ctx.report(_cur->location, Severity::Error, "expected ')' in #if expression");
    return val;
  }
  if (_cur->category == TokenCategory::PPNum) {
    const Token *tok = _cur;
    _cur = _cur->next;
    if (auto lit = parse_int_literal(tok->text, _ctx.layout(), _ctx.options()))
      return {lit->value, lit->is_unsigned()};
    _ctx.report(tok->location, Severity::Error, fmt::format("invalid integer constant '{}' in #if", tok->text));
    return {0, false};
  }
  if (_cur->category == TokenCategory::Char) {
    const Token *tok = _cur;
    _cur = _cur->next;
    // Sign-extend narrow signed character constants from target int width to 64-bit #if arithmetic.
    if (tok->encoding() == LiteralEncoding::None && _ctx.layout().char_is_signed) {
      const u8 int_bytes = _ctx.layout().int_t.size;
      const u64 sign_bit = u64{1} << (int_bytes * 8 - 1);
      u64 bits = tok->value;
      if ((bits & sign_bit) != 0) bits |= ~((sign_bit << 1) - 1);
      return {bits, false};
    }
    return {tok->value, false};
  }
  if (_cur->category == TokenCategory::Ident) {
    const Token *tok = _cur;
    _cur = _cur->next;
    // Per C23 6.10.1, true evaluates to 1; all other remaining identifiers evaluate to 0.
    if (_ctx.options().std >= CStd::C23 && tok->text == "true") return {1, false};
    return {0, false};
  }
  _ctx.report(_cur->location, Severity::Error, fmt::format("unexpected token '{}' in #if", _cur->text));
  _cur = _cur->next;
  return {0, false};
}

} // namespace

Preprocessor::Preprocessor(CompileContext &ctx) : _ctx(ctx), _lexer(ctx) { init_predefined_macros(); }

void Preprocessor::init_predefined_macros() {
  const auto &layout = _ctx.layout();
  define("__STDC__", "1");
  define("__STDC_HOSTED__", "0");
  define("__STDC_UTF_16__", "1");
  define("__STDC_UTF_32__", "1");
  define("__STDC_NO_COMPLEX__", "1");
  define("__STDC_NO_THREADS__", "1");
  if (!layout.has_atomics) define("__STDC_NO_ATOMICS__", "1");

  switch (_ctx.options().std) {
  case CStd::C89: break;
  case CStd::C99: define("__STDC_VERSION__", "199901L"); break;
  case CStd::C11: define("__STDC_VERSION__", "201112L"); break;
  case CStd::C17: define("__STDC_VERSION__", "201710L"); break;
  case CStd::C23: define("__STDC_VERSION__", "202311L"); break;
  }

  define("__ORDER_LITTLE_ENDIAN__", "1234");
  define("__ORDER_BIG_ENDIAN__", "4321");
  define("__BYTE_ORDER__", layout.byte_order == std::endian::big ? "4321" : "1234");

  define("__CHAR_BIT__", "8");
  define("__SIZEOF_SHORT__", std::to_string(layout.short_t.size));
  define("__SIZEOF_INT__", std::to_string(layout.int_t.size));
  define("__SIZEOF_LONG__", std::to_string(layout.long_t.size));
  define("__SIZEOF_LONG_LONG__", std::to_string(layout.llong_t.size));
  define("__SIZEOF_FLOAT__", std::to_string(layout.float_t.size));
  define("__SIZEOF_DOUBLE__", std::to_string(layout.double_t.size));
  define("__SIZEOF_LONG_DOUBLE__", std::to_string(layout.ldouble_t.size));
  define("__SIZEOF_POINTER__", std::to_string(layout.ptr_t.size));
  define("__SIZEOF_SIZE_T__", std::to_string(layout.int_spec(layout.size_type).size));
  define("__SIZEOF_PTRDIFF_T__", std::to_string(layout.int_spec(layout.ptrdiff_type).size));
  define("__SIZEOF_WCHAR_T__", std::to_string(layout.int_spec(layout.wchar_type).size));
  define("__SIZE_TYPE__", int_kind_name(layout.size_type));
  define("__PTRDIFF_TYPE__", int_kind_name(layout.ptrdiff_type));
  define("__WCHAR_TYPE__", int_kind_name(layout.wchar_type));

  if (layout.byte_order == std::endian::big && layout.int_t.size == 2) {
    define("__pep10__", "1");
  } else if (layout.byte_order == std::endian::little && layout.ptr_t.size == 4) {
    define("__riscv", "1");
    define("__riscv_xlen", "32");
  }

  auto add_builtin = [&](std::string name, BuiltinHandler fn) {
    Macro m;
    m.name = name;
    m.is_objlike = true;
    m.handler = std::move(fn);
    _macros[std::move(name)] = std::make_shared<Macro>(std::move(m));
  };

  add_builtin("__FILE__", [this](const Token *tok) {
    const Token *site = tok->origin ? tok->origin : tok;
    const auto id = site->display_file ? site->display_file : site->location.file;
    const std::string_view name = id ? _ctx.sources().name(id) : "<stdin>";
    return make_synthetic_string(tok, name);
  });
  add_builtin("__LINE__", [this](const Token *tok) {
    const Token *site = tok->origin ? tok->origin : tok;
    return make_synthetic_int(tok, site->display_line);
  });
  add_builtin("__COUNTER__", [this](const Token *tok) { return make_synthetic_int(tok, _ctx.next_counter()); });
  add_builtin("__BASE_FILE__", [this](const Token *tok) { return make_synthetic_string(tok, _base_file); });
  add_builtin("__INCLUDE_LEVEL__", [this](const Token *tok) { return make_synthetic_int(tok, _include_depth); });
  add_builtin("__DATE__", [this](const Token *tok) { return make_synthetic_string(tok, "Jan  1 1970"); });
  add_builtin("__TIME__", [this](const Token *tok) { return make_synthetic_string(tok, "00:00:00"); });
}

void Preprocessor::define_cli(std::string_view spec) {
  const auto eq = spec.find('=');
  if (eq == std::string_view::npos) define(spec, "1");
  else define(spec.substr(0, eq), spec.substr(eq + 1));
}

void Preprocessor::define(std::string_view name, std::string_view body) {
  auto list = _lexer.tokenize_string("<built-in>", std::string(body));
  Macro m;
  m.name = std::string(name);
  m.is_objlike = true;
  m.body = list.head;
  const std::string key = m.name;
  _macros[key] = std::make_shared<Macro>(std::move(m));
}

void Preprocessor::undef(std::string_view name) { _macros.erase(std::string(name)); }

bool Preprocessor::is_defined(std::string_view name) const noexcept { return _macros.contains(std::string(name)); }

TokenList Preprocessor::preprocess(support::SourceFileID file_id) {
  _base_file = std::string(_ctx.sources().name(file_id));
  _include_depth = 0;
  _line_delta = 0;
  _display_file_override = {};
  _cond_stack.clear();

  auto raw = _lexer.tokenize(file_id);
  Token *head = preprocess_tokens(raw.head);
  if (!_cond_stack.empty()) _ctx.report({file_id, {}}, Severity::Error, "unterminated conditional directive");

  Token *tail = nullptr;
  for (Token *cur = head; cur && cur->category != TokenCategory::Eof; cur = cur->next) tail = cur;
  return {head, tail};
}

TokenList Preprocessor::preprocess_file(std::string_view path) {
  const std::string normalized = VirtualFS::normalize_path(path);
  auto contents = _ctx.vfs().read(normalized);
  if (!contents) {
    _ctx.report({}, Severity::Error, fmt::format("cannot open source file '{}'", path));
    Token *eof = _ctx.arena().make<Token>();
    eof->category = TokenCategory::Eof;
    eof->set_flag(lex::token_flag::AtBol);
    return {eof, nullptr};
  }
  auto id = _ctx.sources().add(normalized, std::move(contents));
  return preprocess(id);
}

TokenList Preprocessor::preprocess_string(std::string name, std::string contents) {
  auto id = _ctx.sources().add(std::move(name), std::make_shared<const std::string>(std::move(contents)));
  return preprocess(id);
}

Token *Preprocessor::clone_token(const Token *tok) {
  auto *copy = _ctx.arena().make<Token>(*tok);
  copy->next = nullptr;
  return copy;
}

Token *Preprocessor::clone_list(const Token *tok, const Token *end) {
  Token head{};
  Token *cur = &head;
  for (const Token *t = tok; t && t != end && t->category != TokenCategory::Eof; t = t->next)
    cur = cur->next = clone_token(t);
  cur->next = new_eof(tok);
  return head.next;
}

Token *Preprocessor::make_synthetic_int(const Token *origin, i64 value) {
  auto *tok = _ctx.arena().make<Token>();
  tok->category = TokenCategory::PPNum;
  tok->text = copy_to_arena(_ctx.arena(), std::to_string(value));
  tok->location = origin->location;
  tok->display_line = origin->display_line;
  tok->display_file = origin->display_file;
  tok->set_flag(lex::token_flag::AtBol, origin->at_bol());
  tok->set_flag(lex::token_flag::HasSpace, origin->has_space());
  tok->origin = const_cast<Token *>(origin);
  return tok;
}

Token *Preprocessor::make_synthetic_string(const Token *origin, std::string_view text) {
  auto *tok = _ctx.arena().make<Token>();
  tok->category = TokenCategory::String;
  tok->set_subcategory(LiteralEncoding::None);
  tok->text = copy_to_arena(_ctx.arena(), quote_string(text));
  tok->decoded_str = copy_to_arena(_ctx.arena(), text);
  tok->location = origin->location;
  tok->display_line = origin->display_line;
  tok->display_file = origin->display_file;
  tok->set_flag(lex::token_flag::AtBol, origin->at_bol());
  tok->set_flag(lex::token_flag::HasSpace, origin->has_space());
  tok->origin = const_cast<Token *>(origin);
  return tok;
}

Token *Preprocessor::new_eof(const Token *origin) {
  auto *eof = _ctx.arena().make<Token>();
  eof->category = TokenCategory::Eof;
  eof->set_flag(lex::token_flag::AtBol);
  if (origin) {
    eof->location = origin->location;
    eof->display_line = origin->display_line;
    eof->display_file = origin->display_file;
  }
  return eof;
}

Token *Preprocessor::skip_line(Token *tok) {
  while (tok && tok->category != TokenCategory::Eof && !tok->at_bol()) tok = tok->next;
  return tok;
}

Token *Preprocessor::copy_line(Token *&rest, Token *tok) {
  Token head{};
  Token *cur = &head;
  while (tok && tok->category != TokenCategory::Eof && !tok->at_bol()) {
    cur = cur->next = clone_token(tok);
    tok = tok->next;
  }
  cur->next = new_eof(tok);
  rest = tok;
  return head.next;
}

Token *Preprocessor::skip_cond_incl(Token *tok) {
  int nesting = 0;
  while (tok && tok->category != TokenCategory::Eof) {
    if (is_hash(tok)) {
      const Token *dir = tok->next;
      if (is_ident(dir, "if") || is_ident(dir, "ifdef") || is_ident(dir, "ifndef")) {
        ++nesting;
      } else if (is_ident(dir, "endif")) {
        if (nesting == 0) return tok;
        --nesting;
      } else if (nesting == 0 && (is_ident(dir, "else") || is_ident(dir, "elif") || is_ident(dir, "elifdef") ||
                                  is_ident(dir, "elifndef"))) {
        return tok;
      }
    }
    tok = tok->next;
  }
  return tok;
}

bool Preprocessor::eval_const_expr(Token *&rest, Token *tok) {
  Token *expr_toks = copy_line(rest, tok);

  // Replace defined(X) / defined X and __has_include(...) before macro expansion so their operands are not expanded.
  Token head{};
  Token *cur = &head;
  for (Token *t = expr_toks; t && t->category != TokenCategory::Eof;) {
    if (is_ident(t, "defined")) {
      const Token *start = t;
      t = t->next;
      const bool has_paren = t && t->is_punct(Punct::LParen);
      if (has_paren) t = t->next;
      if (!t || t->category != TokenCategory::Ident) {
        _ctx.report(start->location, Severity::Error, "expected macro name after 'defined'");
        cur = cur->next = make_synthetic_int(start, 0);
        continue;
      }
      const bool def = is_defined(t->text);
      t = t->next;
      if (has_paren) {
        if (t && t->is_punct(Punct::RParen)) t = t->next;
        else _ctx.report(start->location, Severity::Error, "expected ')' after defined(macro)");
      }
      cur = cur->next = make_synthetic_int(start, def ? 1 : 0);
      continue;
    }
    if (is_ident(t, "__has_include")) {
      const Token *start = t;
      t = t->next;
      if (!t || !t->is_punct(Punct::LParen)) {
        _ctx.report(start->location, Severity::Error, "expected '(' after __has_include");
        cur = cur->next = make_synthetic_int(start, 0);
        continue;
      }
      t = t->next;
      bool is_angled = false;
      Token *after = t;
      auto hdr = read_include_header(after, t, is_angled);
      t = after;
      if (t && t->is_punct(Punct::RParen)) t = t->next;
      bool found = false;
      if (hdr) {
        const auto includer = start->location.file ? _ctx.sources().name(start->location.file) : std::string_view{};
        found = _ctx.vfs()
                    .resolve_include(*hdr, includer, _ctx.options().quote_include_dirs,
                                     _ctx.options().system_include_dirs, is_angled)
                    .has_value();
      }
      cur = cur->next = make_synthetic_int(start, found ? 1 : 0);
      continue;
    }
    cur = cur->next = clone_token(t);
    t = t->next;
  }
  cur->next = new_eof(expr_toks);

  Token *expanded = expand_tokens(head.next);
  ConstExprEval eval(_ctx, expanded);
  return eval.evaluate() != 0;
}

void Preprocessor::read_macro_definition(Token *&rest, Token *tok) {
  if (!tok || tok->category != TokenCategory::Ident || tok->at_bol()) {
    _ctx.report(tok ? tok->location : support::SourceLocation{}, Severity::Error, "expected macro name");
    rest = skip_line(tok);
    return;
  }

  Macro m;
  m.name = std::string(tok->text);
  tok = tok->next;

  // Function-like macros require '(' immediately following the name with no intervening whitespace.
  if (tok && !tok->at_bol() && !tok->has_space() && tok->is_punct(Punct::LParen)) {
    m.is_objlike = false;
    tok = tok->next;
    while (tok && tok->category != TokenCategory::Eof && !tok->at_bol() && !tok->is_punct(Punct::RParen)) {
      if (!m.params.empty()) {
        if (!tok->is_punct(Punct::Comma)) {
          _ctx.report(tok->location, Severity::Error, "expected ',' in macro parameter list");
          break;
        }
        tok = tok->next;
      }
      if (tok && tok->is_punct(Punct::Dot3)) {
        m.is_variadic = true;
        m.va_args_name = "__VA_ARGS__";
        tok = tok->next;
        break;
      }
      if (!tok || tok->category != TokenCategory::Ident) {
        _ctx.report(tok ? tok->location : support::SourceLocation{}, Severity::Error, "expected macro parameter name");
        break;
      }
      std::string param(tok->text);
      tok = tok->next;
      if (tok && tok->is_punct(Punct::Dot3)) {
        m.is_variadic = true;
        m.va_args_name = std::move(param);
        tok = tok->next;
        break;
      }
      m.params.push_back(std::move(param));
    }
    if (tok && tok->is_punct(Punct::RParen)) tok = tok->next;
    else _ctx.report(tok ? tok->location : support::SourceLocation{}, Severity::Error, "unterminated macro parameter list");
  }

  m.body = copy_line(rest, tok);
  const std::string key = m.name;
  _macros[key] = std::make_shared<Macro>(std::move(m));
}

Token *Preprocessor::stringize(const Token *hash_tok, const Token *arg) {
  return make_synthetic_string(hash_tok, join_tokens(arg));
}

Token *Preprocessor::paste_tokens(const Token *lhs, const Token *rhs) {
  std::string combined;
  combined.reserve(lhs->text.size() + rhs->text.size());
  combined.append(lhs->text);
  combined.append(rhs->text);
  auto list = _lexer.tokenize_string("<paste>", std::move(combined));
  Token *tok = list.head;
  if (!tok || tok->category == TokenCategory::Eof || tok->category == TokenCategory::Invalid ||
      (tok->next && tok->next->category != TokenCategory::Eof)) {
    _ctx.report(lhs->location, Severity::Error, fmt::format("pasting '{}' and '{}' does not produce a valid token", lhs->text, rhs->text));
    return clone_token(lhs);
  }
  tok->next = nullptr;
  tok->location = lhs->location;
  tok->display_line = lhs->display_line;
  tok->display_file = lhs->display_file;
  tok->set_flag(lex::token_flag::AtBol, lhs->at_bol());
  tok->set_flag(lex::token_flag::HasSpace, lhs->has_space());
  return tok;
}

Token *Preprocessor::subst_macro(const Macro &macro, std::vector<MacroArg> &args, const Token *call_site) {
  auto find_arg = [&](std::string_view name) -> MacroArg * {
    for (auto &a : args)
      if (a.name == name) return &a;
    return nullptr;
  };
  auto va_is_empty = [&]() -> bool {
    for (const auto &a : args)
      if (a.is_va_args) return !a.tokens || a.tokens->category == TokenCategory::Eof;
    return true;
  };

  Token head{};
  Token *cur = &head;
  for (const Token *t = macro.body; t && t->category != TokenCategory::Eof;) {
    // Stringizing operator: #param
    if (t->is_punct(Punct::Hash) && t->next && t->next->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(t->next->text)) {
        cur = cur->next = stringize(t, arg->tokens);
        t = t->next->next;
        continue;
      }
    }

    // C23 __VA_OPT__(...) expands its body only when __VA_ARGS__ is non-empty.
    if (macro.is_variadic && is_ident(t, "__VA_OPT__") && t->next && t->next->is_punct(Punct::LParen)) {
      const Token *inner = t->next->next;
      Token opt_head{};
      Token *opt_cur = &opt_head;
      int depth = 1;
      while (inner && inner->category != TokenCategory::Eof && depth > 0) {
        if (inner->is_punct(Punct::LParen)) ++depth;
        else if (inner->is_punct(Punct::RParen) && --depth == 0) break;
        opt_cur = opt_cur->next = clone_token(inner);
        inner = inner->next;
      }
      opt_cur->next = new_eof(t);
      if (!va_is_empty()) {
        Macro sub = macro;
        sub.body = opt_head.next;
        Token *expanded = subst_macro(sub, args, call_site);
        for (Token *e = expanded; e && e->category != TokenCategory::Eof; e = e->next) cur = cur->next = clone_token(e);
      }
      t = (inner && inner->is_punct(Punct::RParen)) ? inner->next : inner;
      continue;
    }

    // GNU comma elision: , ## __VA_ARGS__ drops the comma when variadic arguments are empty.
    if (t->is_punct(Punct::Comma) && t->next && t->next->is_punct(Punct::Hash2) && t->next->next &&
        is_ident(t->next->next, macro.va_args_name)) {
      const auto *va = find_arg(macro.va_args_name);
      if (va && va->tokens && va->tokens->category != TokenCategory::Eof) {
        cur = cur->next = clone_token(t);
        for (Token *v = va->tokens; v && v->category != TokenCategory::Eof; v = v->next)
          cur = cur->next = clone_token(v);
      }
      t = t->next->next->next;
      continue;
    }

    // Token pasting: lhs ## rhs (supports chained a ## b ## c and empty arguments).
    if (t->next && t->next->is_punct(Punct::Hash2)) {
      const auto *lhs_arg = (t->category == TokenCategory::Ident) ? find_arg(t->text) : nullptr;
      Token *acc = lhs_arg ? clone_list(lhs_arg->tokens) : clone_token(t);

      while (t->next && t->next->is_punct(Punct::Hash2)) {
        const Token *rhs_tok = t->next->next;
        if (!rhs_tok || rhs_tok->category == TokenCategory::Eof) {
          t = t->next;
          break;
        }
        const auto *rhs_arg = (rhs_tok->category == TokenCategory::Ident) ? find_arg(rhs_tok->text) : nullptr;
        Token *rhs_list = rhs_arg ? clone_list(rhs_arg->tokens) : clone_token(rhs_tok);

        const bool acc_empty = !acc || acc->category == TokenCategory::Eof;
        const bool rhs_empty = !rhs_list || rhs_list->category == TokenCategory::Eof;

        if (acc_empty && !rhs_empty) {
          acc = rhs_list;
        } else if (!acc_empty && !rhs_empty) {
          Token *prev_lhs = nullptr;
          Token *last_lhs = acc;
          while (last_lhs->next && last_lhs->next->category != TokenCategory::Eof) {
            prev_lhs = last_lhs;
            last_lhs = last_lhs->next;
          }
          Token *pasted = paste_tokens(last_lhs, rhs_list);
          pasted->next = rhs_list->next;
          if (prev_lhs) prev_lhs->next = pasted;
          else acc = pasted;
        }
        t = rhs_tok;
      }

      for (Token *a = acc; a && a->category != TokenCategory::Eof; a = a->next) cur = cur->next = clone_token(a);
      t = t->next;
      continue;
    }

    // Ordinary parameter substitution: prescan (macro-expand) the argument first.
    if (t->category == TokenCategory::Ident) {
      if (auto *arg = find_arg(t->text)) {
        Token *expanded = expand_arg(*arg);
        for (Token *e = expanded; e && e->category != TokenCategory::Eof; e = e->next) {
          Token *c = clone_token(e);
          if (e == expanded) c->set_flag(lex::token_flag::HasSpace, t->has_space());
          cur = cur->next = c;
        }
        t = t->next;
        continue;
      }
    }

    cur = cur->next = clone_token(t);
    t = t->next;
  }

  cur->next = new_eof(call_site);
  return head.next;
}

void Preprocessor::push_lock(std::shared_ptr<Macro> macro, const Token *stop) {
  macro->locked = true;
  _locks.push_back({std::move(macro), stop});
}

void Preprocessor::pop_locks(const Token *tok) {
  while (!_locks.empty() && _locks.back().stop == tok) {
    _locks.back().macro->locked = false;
    _locks.pop_back();
  }
}

bool Preprocessor::expand_macro(Token *&rest, Token *tok) {
  if (!tok || tok->category != TokenCategory::Ident || tok->dont_expand()) return false;
  const auto it = _macros.find(std::string(tok->text));
  if (it == _macros.end()) return false;
  const std::shared_ptr<Macro> macro = it->second;
  if (macro->locked) {
    tok->set_dont_expand();
    return false;
  }

  if (macro->handler) {
    Token *res = macro->handler(tok);
    res->next = tok->next;
    rest = res;
    return true;
  }

  std::vector<MacroArg> args;
  Token *stop = tok->next;
  if (!macro->is_objlike) {
    // A function-like macro name without arguments is an ordinary identifier.
    if (!tok->next || !tok->next->is_punct(Punct::LParen)) return false;
    stop = prepare_args(tok->next);
    if (!stop) {
      _ctx.report(tok->location, Severity::Error, fmt::format("unterminated invocation of macro '{}'", macro->name));
      return false;
    }
    args = read_args(*macro, tok, stop);
  }

  rest = insert_expansion(subst_macro(*macro, args, tok), stop, tok);
  if (rest != stop) push_lock(macro, stop);
  return true;
}

// Links the arguments of an invocation into the stream, running directives between them while no macro is locked.
// Returns the token after the closing parenthesis, or nullptr if the arguments are unterminated.
Token *Preprocessor::prepare_args(Token *lparen) {
  pop_locks(lparen);
  Token *cur = lparen;
  int depth = 0;
  for (Token *tok = lparen->next;;) {
    if (!tok || tok->category == TokenCategory::Eof) return nullptr;
    if (_locks.empty()) {
      if (is_hash(tok)) {
        tok = run_directive(tok, cur);
        continue;
      }
    } else {
      // Leaving an expansion inside the arguments unlocks its macro. A name of a macro still locked stays unexpanded.
      pop_locks(tok);
      if (tok->category == TokenCategory::Ident) {
        const auto it = _macros.find(std::string(tok->text));
        if (it != _macros.end() && it->second->locked) tok->set_dont_expand();
      }
    }

    cur = cur->next = tok;
    if (tok->at_bol()) {
      tok->set_flag(lex::token_flag::AtBol, false);
      tok->set_flag(lex::token_flag::HasSpace);
    }
    if (depth == 0 && tok->is_punct(Punct::RParen)) return tok->next;
    if (tok->is_punct(Punct::LParen)) ++depth;
    else if (tok->is_punct(Punct::RParen)) --depth;
    tok = tok->next;
  }
}

// Splits the arguments linked by prepare_args, which end at the token before stop.
std::vector<Preprocessor::MacroArg> Preprocessor::read_args(const Macro &macro, Token *call, const Token *stop) {
  std::vector<MacroArg> args;
  Token *cur = call->next->next;

  auto read_one_arg = [&](bool read_rest) -> Token * {
    Token arg_head{};
    Token *arg_cur = &arg_head;
    int depth = 0;
    while (cur->next != stop || !cur->is_punct(Punct::RParen)) {
      if (depth == 0 && !read_rest && cur->is_punct(Punct::Comma)) break;
      if (cur->is_punct(Punct::LParen)) ++depth;
      else if (cur->is_punct(Punct::RParen)) --depth;
      arg_cur = arg_cur->next = clone_token(cur);
      cur = cur->next;
    }
    arg_cur->next = new_eof(call);
    return arg_head.next;
  };

  for (std::size_t i = 0; i < macro.params.size(); ++i) {
    if (i > 0) {
      if (cur->is_punct(Punct::Comma)) cur = cur->next;
      else _ctx.report(call->location, Severity::Error, fmt::format("too few arguments to macro '{}'", macro.name));
    }
    args.push_back({macro.params[i], read_one_arg(false)});
  }

  if (macro.is_variadic) {
    Token *va_toks = new_eof(call);
    if (cur->next != stop) {
      if (!macro.params.empty() && cur->is_punct(Punct::Comma)) cur = cur->next;
      va_toks = read_one_arg(true);
    }
    args.push_back({macro.va_args_name, va_toks, nullptr, true});
  }

  if (cur->next != stop)
    _ctx.report(call->location, Severity::Error, fmt::format("too many arguments to macro '{}'", macro.name));
  return args;
}

Token *Preprocessor::expand_arg(MacroArg &arg) {
  if (!arg.expanded) arg.expanded = expand_tokens(clone_list(arg.tokens));
  return arg.expanded;
}

// Links an expansion of call before stop. Returns its first token, or stop if the expansion is empty.
Token *Preprocessor::insert_expansion(Token *body, Token *stop, Token *call) {
  if (!body || body->category == TokenCategory::Eof) {
    if (call->has_space()) stop->set_flag(lex::token_flag::HasSpace);
    // A # after an empty expansion did not start its line, so it must not start a directive.
    if (call->at_bol() && !stop->is_punct(Punct::Hash)) stop->set_flag(lex::token_flag::AtBol);
    return stop;
  }
  Token *site = call->origin ? call->origin : call;
  Token *last = body;
  for (Token *t = body; t && t->category != TokenCategory::Eof; t = t->next) {
    t->origin = site;
    t->display_line = site->display_line;
    t->display_file = site->display_file;
    last = t;
  }
  body->set_flag(lex::token_flag::AtBol, call->at_bol());
  body->set_flag(lex::token_flag::HasSpace, call->has_space());
  last->next = stop;
  return body;
}

std::optional<std::string> Preprocessor::read_include_header(Token *&rest, Token *tok, bool &is_angled) {
  if (!tok || tok->category == TokenCategory::Eof || tok->at_bol()) {
    rest = tok;
    return std::nullopt;
  }
  if (tok->category == TokenCategory::String) {
    is_angled = false;
    rest = tok->next;
    return std::string(tok->decoded_str);
  }
  if (tok->is_punct(Punct::LAngle)) {
    is_angled = true;
    std::string hdr;
    tok = tok->next;
    while (tok && tok->category != TokenCategory::Eof && !tok->at_bol() && !tok->is_punct(Punct::RAngle)) {
      if (!hdr.empty() && tok->has_space()) hdr.push_back(' ');
      hdr.append(tok->text);
      tok = tok->next;
    }
    if (!tok || !tok->is_punct(Punct::RAngle)) {
      rest = skip_line(tok);
      return std::nullopt;
    }
    rest = tok->next;
    return hdr;
  }
  // Computed #include: macro-expand the line and retry.
  Token *line = copy_line(rest, tok);
  Token *expanded = expand_tokens(line);
  Token *unused = nullptr;
  return read_include_header(unused, expanded, is_angled);
}

Token *Preprocessor::include_file(Token *directive_tok, std::string_view path) {
  const std::string normalized = VirtualFS::normalize_path(path);
  if (_pragma_once.contains(normalized)) return new_eof(directive_tok);
  if (_include_depth >= MAX_INCLUDE_DEPTH) {
    _ctx.report(directive_tok->location, Severity::Error, "maximum #include nesting depth exceeded");
    return new_eof(directive_tok);
  }

  auto contents = _ctx.vfs().read(normalized);
  if (!contents) {
    _ctx.report(directive_tok->location, Severity::Error, fmt::format("cannot open included file '{}'", path));
    return new_eof(directive_tok);
  }

  auto id = _ctx.sources().add(normalized, std::move(contents));
  const u32 saved_delta = _line_delta;
  const auto saved_display = _display_file_override;
  _line_delta = 0;
  _display_file_override = {};

  ++_include_depth;
  auto raw = _lexer.tokenize(id);
  Token *included = preprocess_tokens(raw.head);
  --_include_depth;

  _line_delta = saved_delta;
  _display_file_override = saved_display;
  return included;
}

void Preprocessor::handle_line_directive(Token *&rest, Token *tok) {
  Token *line = expand_tokens(copy_line(rest, tok));
  if (!line || line->category != TokenCategory::PPNum) {
    _ctx.report(tok->location, Severity::Error, "expected line number in #line directive");
    return;
  }
  auto num = parse_int_literal(line->text, _ctx.layout(), _ctx.options());
  if (!num) {
    _ctx.report(line->location, Severity::Error, "invalid line number in #line directive");
    return;
  }
  // Next physical line is (tok->location.span.lower.row + 2) in 1-based coordinates.
  const u32 next_phys = static_cast<u32>(tok->location.span.lower().row) + 2;
  _line_delta = static_cast<u32>(num->value) - next_phys;
  if (line->next && line->next->category == TokenCategory::String) {
    _display_file_override =
        _ctx.sources().add(std::string(line->next->decoded_str), std::make_shared<const std::string>());
  }
}

Token *Preprocessor::preprocess_tokens(Token *tok) {
  Token head{};
  Token *cur = &head;
  for (; tok && tok->category != TokenCategory::Eof; pop_locks(tok)) {
    if (!tok->origin) {
      if (_line_delta != 0) tok->display_line += _line_delta;
      if (_display_file_override) tok->display_file = _display_file_override;
    }
    if (expand_macro(tok, tok)) continue;
    // A # inside an expansion is an ordinary token.
    if (is_hash(tok) && _locks.empty()) {
      tok = run_directive(tok, cur);
      continue;
    }
    cur = cur->next = tok;
    tok = tok->next;
  }
  cur->next = tok ? tok : new_eof(nullptr);
  return head.next;
}

Token *Preprocessor::expand_tokens(Token *tok) {
  Token head{};
  Token *cur = &head;
  for (; tok && tok->category != TokenCategory::Eof; pop_locks(tok)) {
    if (expand_macro(tok, tok)) continue;
    cur = cur->next = tok;
    tok = tok->next;
  }
  cur->next = tok ? tok : new_eof(nullptr);
  return head.next;
}

// Runs the directive starting at hash_tok and returns the token after it. Appends included tokens to out.
Token *Preprocessor::run_directive(Token *hash_tok, Token *&out) {
  Token *tok = hash_tok->next;

  // Null directive (# alone on a line).
  if (!tok || tok->at_bol() || tok->category == TokenCategory::Eof) return tok;

  if (is_ident(tok, "include") || is_ident(tok, "include_next")) {
    const bool is_next = (tok->text == "include_next");
    bool is_angled = false;
    Token *after_hdr = nullptr;
    auto hdr = read_include_header(after_hdr, tok->next, is_angled);
    tok = skip_line(after_hdr);
    if (!hdr) {
      _ctx.report(hash_tok->location, Severity::Error, "expected filename in #include");
      return tok;
    }
    const auto includer = hash_tok->location.file ? _ctx.sources().name(hash_tok->location.file) : std::string_view{};
    std::span<const std::string> quote_dirs = _ctx.options().quote_include_dirs;
    std::span<const std::string> sys_dirs = _ctx.options().system_include_dirs;
    if (is_next) {
      // For #include_next, skip system directories up to and including the directory of the current file.
      for (std::size_t i = 0; i < sys_dirs.size(); ++i) {
        if (includer.starts_with(VirtualFS::normalize_path(sys_dirs[i]))) {
          sys_dirs = sys_dirs.subspan(i + 1);
          quote_dirs = {};
          is_angled = true;
          break;
        }
      }
    }
    auto resolved = _ctx.vfs().resolve_include(*hdr, includer, quote_dirs, sys_dirs, is_angled);
    if (!resolved) {
      _ctx.report(hash_tok->location, Severity::Error, fmt::format("header '{}' not found", *hdr));
      return tok;
    }
    Token *included = include_file(hash_tok, *resolved);
    for (Token *t = included; t && t->category != TokenCategory::Eof; t = t->next) out = out->next = t;
    return tok;
  }

  if (is_ident(tok, "define")) {
    read_macro_definition(tok, tok->next);
    return tok;
  }

  if (is_ident(tok, "undef")) {
    tok = tok->next;
    if (tok && tok->category == TokenCategory::Ident && !tok->at_bol()) {
      undef(tok->text);
      tok = skip_line(tok->next);
    } else {
      _ctx.report(hash_tok->location, Severity::Error, "expected macro name in #undef");
      tok = skip_line(tok);
    }
    return tok;
  }

  if (is_ident(tok, "if")) {
    const bool val = eval_const_expr(tok, tok->next);
    _cond_stack.push_back({CondState::Kind::Then, val, val});
    if (!val) tok = skip_cond_incl(tok);
    return tok;
  }

  if (is_ident(tok, "ifdef") || is_ident(tok, "ifndef")) {
    const bool negated = (tok->text == "ifndef");
    tok = tok->next;
    bool val = false;
    if (tok && tok->category == TokenCategory::Ident && !tok->at_bol()) {
      val = is_defined(tok->text);
      tok = skip_line(tok->next);
    } else {
      _ctx.report(hash_tok->location, Severity::Error, "expected macro name in #ifdef/#ifndef");
      tok = skip_line(tok);
    }
    if (negated) val = !val;
    _cond_stack.push_back({CondState::Kind::Then, val, val});
    if (!val) tok = skip_cond_incl(tok);
    return tok;
  }

  if (is_ident(tok, "elif") || is_ident(tok, "elifdef") || is_ident(tok, "elifndef")) {
    if (_cond_stack.empty() || _cond_stack.back().kind == CondState::Kind::Else) {
      _ctx.report(hash_tok->location, Severity::Error, "stray #elif directive");
      tok = skip_line(tok->next);
      return tok;
    }
    auto &top = _cond_stack.back();
    top.kind = CondState::Kind::Elif;
    if (top.seen_true) {
      top.included = false;
      tok = skip_cond_incl(skip_line(tok->next));
      return tok;
    }
    bool val = false;
    if (tok->text == "elif") {
      val = eval_const_expr(tok, tok->next);
    } else {
      const bool negated = (tok->text == "elifndef");
      tok = tok->next;
      if (tok && tok->category == TokenCategory::Ident && !tok->at_bol()) {
        val = is_defined(tok->text);
        tok = skip_line(tok->next);
      } else {
        _ctx.report(hash_tok->location, Severity::Error, "expected macro name in #elifdef/#elifndef");
        tok = skip_line(tok);
      }
      if (negated) val = !val;
    }
    top.included = val;
    top.seen_true = val;
    if (!val) tok = skip_cond_incl(tok);
    return tok;
  }

  if (is_ident(tok, "else")) {
    if (_cond_stack.empty() || _cond_stack.back().kind == CondState::Kind::Else) {
      _ctx.report(hash_tok->location, Severity::Error, "stray #else directive");
      tok = skip_line(tok->next);
      return tok;
    }
    auto &top = _cond_stack.back();
    top.kind = CondState::Kind::Else;
    top.included = !top.seen_true;
    tok = skip_line(tok->next);
    if (!top.included) tok = skip_cond_incl(tok);
    return tok;
  }

  if (is_ident(tok, "endif")) {
    if (_cond_stack.empty()) _ctx.report(hash_tok->location, Severity::Error, "stray #endif directive");
    else _cond_stack.pop_back();
    tok = skip_line(tok->next);
    return tok;
  }

  if (is_ident(tok, "line")) {
    handle_line_directive(tok, tok->next);
    return tok;
  }

  if (is_ident(tok, "error") || is_ident(tok, "warning")) {
    const Severity sev = (tok->text == "error") ? Severity::Error : Severity::Warning;
    Token *msg_toks = copy_line(tok, tok->next);
    _ctx.report(hash_tok->location, sev, join_tokens(msg_toks));
    return tok;
  }

  if (is_ident(tok, "pragma")) {
    if (is_ident(tok->next, "once") && hash_tok->location.file) {
      _pragma_once.insert(VirtualFS::normalize_path(_ctx.sources().name(hash_tok->location.file)));
    }
    tok = skip_line(tok->next);
    return tok;
  }

  _ctx.report(hash_tok->location, Severity::Error, fmt::format("invalid preprocessing directive '#{}'", tok->text));
  return skip_line(tok->next);
}

void report_invalid_tokens(const Token *head, CompileContext &ctx) {
  for (const Token *t = head; t && t->category != TokenCategory::Eof; t = t->next) {
    if (t->category == TokenCategory::Invalid)
      ctx.report(t->location, Severity::Error, std::string(to_string(t->lex_error())));
    else if (t->is_punct(Punct::Other))
      ctx.report(t->location, Severity::Error, fmt::format("stray '{}' in program", t->text));
  }
}

std::string format_preprocessed(const Token *head, const CompileContext &ctx, bool line_markers) {
  std::string out;
  u32 cur_line = 1;
  support::SourceFileID cur_file;
  bool at_line_start = true;

  for (const Token *tok = head; tok && tok->category != TokenCategory::Eof; tok = tok->next) {
    const auto tok_file = tok->display_file ? tok->display_file : tok->location.file;
    if (line_markers && tok->at_bol() && (tok_file != cur_file || tok->display_line != cur_line)) {
      if (!at_line_start) out.push_back('\n');
      const std::string_view fname = tok_file ? ctx.sources().name(tok_file) : "<stdin>";
      out.append(fmt::format("# {} {}\n", tok->display_line, quote_string(fname)));
      cur_file = tok_file;
      cur_line = tok->display_line;
      at_line_start = true;
    } else if (tok->at_bol() && !at_line_start) {
      out.push_back('\n');
      ++cur_line;
      at_line_start = true;
    } else if (!at_line_start && tok->has_space()) {
      out.push_back(' ');
    }

    out.append(tok->text);
    at_line_start = false;
  }

  if (!at_line_start) out.push_back('\n');
  return out;
}

} // namespace pepp::tc::c
