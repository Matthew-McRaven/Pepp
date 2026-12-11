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
#include <charconv>
#include <utility>
#include "core/langs/c/int_literal.hpp"
#include "core/math/bitmanip/mask.hpp"
#include "core/math/bitmanip/strings.hpp"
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
  auto *mem = static_cast<char *>(arena.allocate(text.size(), 1));
  std::ranges::copy(text, mem);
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

// Spells the list starting at tok as a string literal. Escapes \ and " only inside string and character literals,
// and inside invalid tokens (e.g., an unclosed literal).
std::string stringize_text(const Token *tok) {
  std::string out = "\"";
  for (const Token *t = tok; t && t->category != TokenCategory::Eof; t = t->next) {
    if (t != tok && t->has_space()) out.push_back(' ');
    const bool escape = t->category == TokenCategory::String || t->category == TokenCategory::Char ||
                        t->category == TokenCategory::Invalid;
    for (char c : t->text) {
      if (escape && (c == '\\' || c == '"')) out.push_back('\\');
      out.push_back(c);
    }
  }
  out.push_back('"');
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

// An intmax_t or uintmax_t value, sign- or zero-extended to 64 bits.
struct PPValue {
  u64 bits = 0;
  bool is_unsigned = false;
};

struct BinaryOp {
  Punct punct;
  // Higher binds tighter.
  u8 precedence;
};

constexpr BinaryOp binary_ops[] = {
    {Punct::Pipe2, 1},    {Punct::Amp2, 2},     {Punct::Pipe, 3},   {Punct::Caret, 4},    {Punct::Amp, 5},
    {Punct::Eq2, 6},      {Punct::BangEq, 6},   {Punct::LAngle, 7}, {Punct::LAngleEq, 7}, {Punct::RAngle, 7},
    {Punct::RAngleEq, 7}, {Punct::LAngle2, 8},  {Punct::RAngle2, 8}, {Punct::Plus, 9},    {Punct::Minus, 9},
    {Punct::Star, 10},    {Punct::Slash, 10},   {Punct::Percent, 10},
};

// Returns the precedence of tok as a binary operator, or 0 if it is not one.
u8 binary_precedence(const Token *tok) noexcept {
  if (!tok || tok->category != TokenCategory::Punct) return 0;
  for (const auto &op : binary_ops)
    if (op.punct == tok->punct()) return op.precedence;
  return 0;
}

// Evaluator for #if and #elif integer constant expressions, which have the width of intmax_t.
class ConstExprEval {
public:
  ConstExprEval(CompileContext &ctx, const Token *head)
      : _ctx(ctx), _cur(head), _width(ctx.layout().int_spec(ctx.layout().intmax_type).size) {}

  i64 evaluate() {
    const PPValue val = parse_conditional();
    if (_cur && _cur->category != TokenCategory::Eof)
      _ctx.report(_cur->location, Severity::Error, "extra tokens in #if expression");
    return static_cast<i64>(val.bits);
  }

private:
  PPValue parse_conditional();
  // Parses operators that bind at least as tightly as min_precedence.
  PPValue parse_binary(u8 min_precedence);
  PPValue parse_unary();
  PPValue parse_primary();
  PPValue apply(const Token *op, PPValue lhs, PPValue rhs);
  // Wraps bits to the width of intmax_t.
  PPValue wrap(u64 bits, bool is_unsigned) const noexcept {
    return {is_unsigned ? bits & bits::mask(_width) : bits::sign_extend(bits, _width), is_unsigned};
  }

  bool consume(Punct p) noexcept {
    if (_cur && _cur->is_punct(p)) {
      _cur = _cur->next;
      return true;
    }
    return false;
  }

  CompileContext &_ctx;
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
    _cur = _cur->next;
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
  // A shift has the type of its left operand. Counts past the width are undefined, so we shift out every bit.
  case Punct::LAngle2: return wrap(rhs.bits < width_bits ? lhs.bits << rhs.bits : 0, lhs.is_unsigned);
  case Punct::RAngle2:
    if (lhs.is_unsigned) return wrap(rhs.bits < width_bits ? lhs.bits >> rhs.bits : 0, true);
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
  if (!_cur || _cur->category == TokenCategory::Eof) {
    if (_cur) _ctx.report(_cur->location, Severity::Error, "expected expression in #if");
    return {0, false};
  }
  if (consume(Punct::LParen)) {
    const PPValue val = parse_conditional();
    if (!consume(Punct::RParen)) _ctx.report(_cur->location, Severity::Error, "expected ')' in #if expression");
    return val;
  }
  if (_cur->is_category(CCategory::PPNum)) {
    const Token *tok = _cur;
    _cur = _cur->next;
    if (auto lit = parse_int_literal(tok->text, _ctx.layout(), _ctx.options()))
      return wrap(lit->value, lit->is_unsigned());
    _ctx.report(tok->location, Severity::Error, fmt::format("invalid integer constant '{}' in #if", tok->text));
    return {0, false};
  }
  if (_cur->category == TokenCategory::Char) {
    const Token *tok = _cur;
    _cur = _cur->next;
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
    _cur = _cur->next;
    // Per C23 6.10.1, true evaluates to 1; all other remaining identifiers evaluate to 0.
    if (_ctx.options().std >= CStd::C23 && tok->text == "true") return {1, false};
    return {0, false};
  }
  _ctx.report(_cur->location, Severity::Error, fmt::format("unexpected token '{}' in #if", _cur->text));
  _cur = _cur->next;
  return {0, false};
}

// Returns true if c may continue an identifier or pp-number, including bytes that start a UCN or a \ escape.
constexpr bool continues_word(char c) noexcept {
  return bits::is_ascii_ident(c) || c == '$' || c == '\\' || static_cast<unsigned char>(c) >= 0x80;
}

// Returns true if printing tok right after prev would lex differently (e.g., + then + as ++).
bool would_paste(const Token *prev, const Token *tok) {
  const std::string_view prev_text = prev->text, tok_text = tok->text;
  if (prev_text.empty() || tok_text.empty()) return false;
  const char last_char = prev_text.back(), first_char = tok_text.front();
  const bool is_number = prev->is_category(CCategory::PPNum) || prev->category == TokenCategory::Int ||
                         prev->is_category(CCategory::Float);
  // An identifier may become an encoding prefix, and a number may take a digit separator.
  if (continues_word(last_char) && (continues_word(first_char) || first_char == '"' || first_char == '\''))
    return true;
  if (is_number && (first_char == '.' || ((first_char == '+' || first_char == '-') &&
                                          std::string_view("eEpP").contains(last_char))))
    return true;
  if (prev->category != TokenCategory::Punct) return false;
  if (last_char == '.' && (bits::is_ascii_digit(first_char) || first_char == '.')) return true;
  if (last_char == '/' && (first_char == '/' || first_char == '*')) return true;
  std::string joined(prev_text);
  joined.append(tok_text.substr(0, 2));
  const auto match = match_punct(joined, true);
  return match && match->second > prev_text.size();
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
  define("__SIZEOF_SHORT__", fmt::to_string(layout.short_t.size));
  define("__SIZEOF_INT__", fmt::to_string(layout.int_t.size));
  define("__SIZEOF_LONG__", fmt::to_string(layout.long_t.size));
  define("__SIZEOF_LONG_LONG__", fmt::to_string(layout.llong_t.size));
  define("__SIZEOF_FLOAT__", fmt::to_string(layout.float_t.size));
  define("__SIZEOF_DOUBLE__", fmt::to_string(layout.double_t.size));
  define("__SIZEOF_LONG_DOUBLE__", fmt::to_string(layout.ldouble_t.size));
  define("__SIZEOF_POINTER__", fmt::to_string(layout.ptr_t.size));
  define("__SIZEOF_SIZE_T__", fmt::to_string(layout.int_spec(layout.size_type).size));
  define("__SIZEOF_PTRDIFF_T__", fmt::to_string(layout.int_spec(layout.ptrdiff_type).size));
  define("__SIZEOF_WCHAR_T__", fmt::to_string(layout.int_spec(layout.wchar_type).size));
  define("__SIZE_TYPE__", int_kind_name(layout.size_type));
  define("__PTRDIFF_TYPE__", int_kind_name(layout.ptrdiff_type));
  define("__WCHAR_TYPE__", int_kind_name(layout.wchar_type));

  switch (layout.arch) {
  case Architecture::PEP10: define("__pep10__", "1"); break;
  case Architecture::RISCV:
    define("__riscv", "1");
    define("__riscv_xlen", fmt::to_string(layout.ptr_t.size * 8));
    break;
  default: break;
  }

  constexpr std::pair<std::string_view, Builtin> builtins[] = {
      {"__FILE__", Builtin::File},
      {"__LINE__", Builtin::Line},
      {"__COUNTER__", Builtin::Counter},
      {"__BASE_FILE__", Builtin::BaseFile},
      {"__INCLUDE_LEVEL__", Builtin::IncludeLevel},
      {"__DATE__", Builtin::Date},
      {"__TIME__", Builtin::Time},
      {"__has_include", Builtin::HasInclude},
      {"__has_include_next", Builtin::HasIncludeNext},
      {"__has_attribute", Builtin::HasFeature},
      {"__has_c_attribute", Builtin::HasFeature},
      {"__has_builtin", Builtin::HasFeature},
  };
  for (const auto &[name, builtin] : builtins) add_macro(std::string(name), {.builtin = builtin});
}

void Preprocessor::define_cli(std::string_view spec) {
  const auto eq = spec.find('=');
  if (eq == std::string_view::npos) define(spec, "1");
  else define(spec.substr(0, eq), spec.substr(eq + 1));
}

void Preprocessor::define(std::string_view name, std::string_view body) {
  auto list = _lexer.tokenize(body);
  Macro m;
  m.body = list.head;
  add_macro(std::string(name), std::move(m));
}

void Preprocessor::add_macro(std::string name, Macro macro) {
  _macros[std::move(name)] = std::make_shared<Macro>(std::move(macro));
}

void Preprocessor::undef(std::string_view name) {
  if (const auto it = _macros.find(name); it != _macros.end()) _macros.erase(it);
}

bool Preprocessor::is_defined(std::string_view name) const noexcept { return _macros.contains(name); }

TokenList Preprocessor::preprocess(support::SourceFileID file_id) {
  _base_file = std::string(_ctx.sources().name(file_id));
  _include_depth = 0;
  _line_delta = 0;
  _display_file_override = {};
  _cond_stack.clear();

  auto raw = _lexer.tokenize(file_id);
  TokenList out = preprocess_tokens(raw.head);
  if (!_cond_stack.empty()) _ctx.report({file_id, {}}, Severity::Error, "unterminated conditional directive");
  return out;
}

TokenList Preprocessor::preprocess_file(std::string_view path) {
  const std::string normalized = VirtualFS::normalize_path(path);
  auto id = load_file(normalized);
  if (!id) {
    _ctx.report({}, Severity::Error, fmt::format("cannot open source file '{}'", path));
    return empty_list();
  }
  return preprocess(id);
}

TokenList Preprocessor::empty_list() {
  Token *eof = _ctx.arena().make<Token>();
  eof->category = TokenCategory::Eof;
  eof->set_flag(lex::TokenFlag::AtBol);
  return {eof, nullptr};
}

support::SourceFileID Preprocessor::load_file(const std::string &normalized) {
  auto &sources = _ctx.sources();
  if (auto id = sources.find(normalized); id && sources.has_contents(id)) return id;
  auto contents = _ctx.vfs().read(normalized);
  if (!contents) return {};
  auto id = sources.find_or_add(normalized);
  sources.set_contents(id, *contents);
  return id;
}

TokenList Preprocessor::preprocess_string(std::string name, std::string contents) {
  auto id = _ctx.sources().find_or_add(std::move(name));
  if (!_ctx.sources().set_contents(id, contents)) {
    _ctx.report({}, Severity::Error, fmt::format("source '{}' was already read", _ctx.sources().name(id)));
    return empty_list();
  }
  return preprocess(id);
}

Token *Preprocessor::clone_token(const Token *tok) {
  auto *copy = _ctx.arena().make<Token>(*tok);
  copy->next = nullptr;
  return copy;
}

Token *Preprocessor::clone_list(const Token *tok, const Token *end) {
  TokenList out;
  for (const Token *t = tok; t && t != end && t->category != TokenCategory::Eof; t = t->next)
    out.push_back(clone_token(t));
  return out.end_with(new_eof(tok));
}

Token *Preprocessor::make_synthetic_int(const Token *origin, i64 value) {
  auto *tok = _ctx.arena().make<Token>();
  tok->category = lex::category_of(CCategory::PPNum);
  tok->text = copy_to_arena(_ctx.arena(), fmt::to_string(value));
  tok->location = origin->location;
  tok->display_line = origin->display_line;
  tok->display_file = origin->display_file;
  tok->set_flag(lex::TokenFlag::AtBol, origin->at_bol());
  tok->set_flag(lex::TokenFlag::HasSpace, origin->has_space());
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
  tok->set_flag(lex::TokenFlag::AtBol, origin->at_bol());
  tok->set_flag(lex::TokenFlag::HasSpace, origin->has_space());
  tok->origin = const_cast<Token *>(origin);
  return tok;
}

Token *Preprocessor::new_eof(const Token *origin) {
  auto *eof = _ctx.arena().make<Token>();
  eof->category = TokenCategory::Eof;
  eof->set_flag(lex::TokenFlag::AtBol);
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

Preprocessor::CopiedLine Preprocessor::copy_line(Token *tok) {
  TokenList out;
  while (tok && tok->category != TokenCategory::Eof && !tok->at_bol()) {
    out.push_back(clone_token(tok));
    tok = tok->next;
  }
  return {out.end_with(new_eof(tok)), tok};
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

bool Preprocessor::eval_const_expr(Token *line) {
  ConstExprEval eval(_ctx, read_const_expr(line));
  return eval.evaluate() != 0;
}

void Preprocessor::pop_locks_until(Token *tok, const Token *end) {
  for (; tok != end; tok = tok->next) pop_locks(tok);
}

Token *Preprocessor::read_const_expr(Token *tok) {
  TokenList out;
  for (; tok && tok->category != TokenCategory::Eof; pop_locks(tok)) {
    if (Token *next = expand_macro(tok)) {
      tok = next;
      continue;
    }

    if (is_ident(tok, "defined")) {
      Token *start = tok;
      Token *t = tok->next;
      const bool has_paren = t->is_punct(Punct::LParen);
      if (has_paren) t = t->next;
      bool def = false;
      if (t->category == TokenCategory::Ident) {
        def = is_defined(t->text);
        t = t->next;
      } else {
        _ctx.report(start->location, Severity::Error, "expected macro name after 'defined'");
      }
      if (has_paren) {
        if (t->is_punct(Punct::RParen)) t = t->next;
        else _ctx.report(start->location, Severity::Error, "expected ')' after defined(macro)");
      }
      // The operand may hold the stop token of an expansion that produced defined.
      pop_locks_until(start, t);
      out.push_back(make_synthetic_int(start, def ? 1 : 0));
      tok = t;
      continue;
    }

    out.push_back(tok);
    tok = tok->next;
  }
  return out.end_with(tok ? tok : new_eof(nullptr));
}

Token *Preprocessor::read_macro_definition(Token *tok) {
  if (!tok || tok->category != TokenCategory::Ident || tok->at_bol()) {
    _ctx.report(tok ? tok->location : support::SourceLocation{}, Severity::Error, "expected macro name");
    return skip_line(tok);
  }

  Macro m;
  std::string name(tok->text);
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
        m.va_args_name = "__VA_ARGS__";
        tok = tok->next;
        break;
      }
      if (!tok || tok->category != TokenCategory::Ident) {
        _ctx.report(tok ? tok->location : support::SourceLocation{}, Severity::Error, "expected macro parameter name");
        break;
      }
      std::string param(tok->text);
      if (std::ranges::find(m.params, param) != m.params.end()) {
        _ctx.report(tok->location, Severity::Error, fmt::format("duplicate macro parameter '{}'", param));
        return skip_line(tok);
      }
      tok = tok->next;
      if (tok && tok->is_punct(Punct::Dot3)) {
        m.va_args_name = std::move(param);
        tok = tok->next;
        break;
      }
      m.params.push_back(std::move(param));
    }
    if (tok && tok->is_punct(Punct::RParen)) tok = tok->next;
    else _ctx.report(tok ? tok->location : support::SourceLocation{}, Severity::Error, "unterminated macro parameter list");
  }

  const auto [body, next] = copy_line(tok);
  m.body = body;
  if (check_macro_body(m)) add_macro(std::move(name), std::move(m));
  return next;
}

bool Preprocessor::check_macro_body(const Macro &macro) {
  const Token *last = nullptr;
  for (const Token *t = macro.body; t && t->category != TokenCategory::Eof; t = t->next) {
    if (!macro.is_objlike && t->is_punct(Punct::Hash)) {
      const Token *operand = t->next;
      const bool is_param =
          operand && operand->category == TokenCategory::Ident &&
          (std::ranges::find(macro.params, operand->text) != macro.params.end() ||
           operand->text == macro.va_args_name || (macro.is_variadic() && operand->text == "__VA_OPT__"));
      if (!is_param) {
        _ctx.report(t->location, Severity::Error, "'#' is not followed by a macro parameter");
        return false;
      }
    }
    last = t;
  }
  if (last && (macro.body->is_punct(Punct::Hash2) || last->is_punct(Punct::Hash2))) {
    const Token *at = macro.body->is_punct(Punct::Hash2) ? macro.body : last;
    _ctx.report(at->location, Severity::Error, "'##' cannot appear at either end of a macro expansion");
    return false;
  }
  return true;
}

Token *Preprocessor::stringize(const Token *hash_tok, const Token *arg) {
  Token *tok = _lexer.tokenize(stringize_text(arg)).head;
  tok->next = nullptr;
  tok->location = hash_tok->location;
  tok->display_line = hash_tok->display_line;
  tok->display_file = hash_tok->display_file;
  tok->set_flag(lex::TokenFlag::AtBol, hash_tok->at_bol());
  tok->set_flag(lex::TokenFlag::HasSpace, hash_tok->has_space());
  return tok;
}

Token *Preprocessor::paste_tokens(const Token *lhs, const Token *rhs) {
  std::string combined;
  combined.reserve(lhs->text.size() + rhs->text.size());
  combined.append(lhs->text);
  combined.append(rhs->text);
  auto list = _lexer.tokenize(combined);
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
  tok->set_flag(lex::TokenFlag::AtBol, lhs->at_bol());
  tok->set_flag(lex::TokenFlag::HasSpace, lhs->has_space());
  return tok;
}

Token *Preprocessor::subst_macro(const Macro &macro, const Token *body, std::vector<MacroArg> &args,
                                 const Token *call_site) {
  auto find_arg = [&](std::string_view name) -> MacroArg * {
    for (auto &a : args)
      if (a.name == name) return &a;
    return nullptr;
  };
  // Test the variable arguments after macro replacement, as slimcc does.
  auto va_is_empty = [&]() -> bool {
    for (auto &a : args) {
      if (!a.is_va_args) continue;
      const Token *expanded = expand_arg(a);
      return !expanded || expanded->category == TokenCategory::Eof;
    }
    return true;
  };
  // Returns the unexpanded tokens of the paste operand starting at t, a parameter, #parameter, or any other token.
  // Moves t to the operand's last token.
  auto read_operand = [&](const Token *&t) -> Token * {
    if (t->is_punct(Punct::Hash) && t->next && t->next->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(t->next->text)) {
        const Token *hash = t;
        t = t->next;
        return stringize(hash, arg->tokens);
      }
    }
    if (t->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(t->text)) return clone_list(arg->tokens);
    }
    return clone_token(t);
  };

  TokenList out;
  // Empty parameters and __VA_OPT__ pass their leading space to the next token, as slimcc's placemarkers do.
  bool pending_space = false;
  auto place = [&](Token *tok) {
    if (pending_space) tok->set_flag(lex::TokenFlag::HasSpace);
    pending_space = false;
    out.push_back(tok);
  };
  // Place the expansion of origin, a parameter or __VA_OPT__, whose leading space goes to the first token placed.
  auto place_expansion = [&](Token *expanded, const Token *origin) {
    if (!expanded || expanded->category == TokenCategory::Eof) pending_space |= origin->has_space();
    for (Token *e = expanded; e && e->category != TokenCategory::Eof; e = e->next) {
      Token *c = clone_token(e);
      if (e == expanded) c->set_flag(lex::TokenFlag::HasSpace, origin->has_space());
      place(c);
    }
  };
  for (const Token *t = body; t && t->category != TokenCategory::Eof;) {
    // C23 __VA_OPT__(...) expands its body only when __VA_ARGS__ is non-empty.
    if (macro.is_variadic() && is_ident(t, "__VA_OPT__") && t->next && t->next->is_punct(Punct::LParen)) {
      const Token *inner = t->next->next;
      TokenList va_opt;
      int depth = 1;
      while (inner && inner->category != TokenCategory::Eof && depth > 0) {
        if (inner->is_punct(Punct::LParen)) ++depth;
        else if (inner->is_punct(Punct::RParen) && --depth == 0) break;
        va_opt.push_back(clone_token(inner));
        inner = inner->next;
      }
      va_opt.end_with(new_eof(t));
      place_expansion(va_is_empty() ? nullptr : subst_macro(macro, va_opt.head, args, call_site), t);
      t = (inner && inner->is_punct(Punct::RParen)) ? inner->next : inner;
      continue;
    }

    // GNU comma elision: , ## __VA_ARGS__ drops the comma when variadic arguments are empty.
    if (t->is_punct(Punct::Comma) && t->next && t->next->is_punct(Punct::Hash2) && t->next->next &&
        is_ident(t->next->next, macro.va_args_name)) {
      const auto *va = find_arg(macro.va_args_name);
      if (va && va->tokens && va->tokens->category != TokenCategory::Eof) {
        place(clone_token(t));
        place_expansion(va->tokens, t->next->next);
      }
      t = t->next->next->next;
      continue;
    }

    // Token pasting: lhs ## rhs (supports chained a ## b ## c and empty arguments).
    const Token *operand_end = t;
    if (t->is_punct(Punct::Hash) && t->next && t->next->category == TokenCategory::Ident && find_arg(t->next->text))
      operand_end = t->next;
    if (operand_end->next && operand_end->next->is_punct(Punct::Hash2)) {
      // Like a parameter, an operand's first token takes the space before the operand, and an empty operand passes
      // that space on.
      auto take_space = [&](Token *operand, const Token *origin) {
        if (!operand || operand->category == TokenCategory::Eof) pending_space |= origin->has_space();
        else operand->set_flag(lex::TokenFlag::HasSpace, origin->has_space());
      };
      const Token *operand_start = t;
      Token *acc = read_operand(t);
      take_space(acc, operand_start);

      while (t->next && t->next->is_punct(Punct::Hash2)) {
        const Token *rhs_tok = t->next->next;
        if (!rhs_tok || rhs_tok->category == TokenCategory::Eof) {
          t = t->next;
          break;
        }
        t = rhs_tok;
        Token *rhs_list = read_operand(t);

        const bool acc_empty = !acc || acc->category == TokenCategory::Eof;
        const bool rhs_empty = !rhs_list || rhs_list->category == TokenCategory::Eof;

        if (acc_empty) {
          take_space(rhs_list, rhs_tok);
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
      }

      for (Token *a = acc; a && a->category != TokenCategory::Eof; a = a->next) place(clone_token(a));
      t = t->next;
      continue;
    }

    // Stringizing operator: #param
    if (t->is_punct(Punct::Hash) && t->next && t->next->category == TokenCategory::Ident) {
      if (const auto *arg = find_arg(t->next->text)) {
        place(stringize(t, arg->tokens));
        t = t->next->next;
        continue;
      }
    }

    // Ordinary parameter substitution: prescan (macro-expand) the argument first.
    if (t->category == TokenCategory::Ident) {
      if (auto *arg = find_arg(t->text)) {
        place_expansion(expand_arg(*arg), t);
        t = t->next;
        continue;
      }
    }

    place(clone_token(t));
    t = t->next;
  }

  return out.end_with(new_eof(call_site));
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

Token *Preprocessor::expand_macro(Token *tok) {
  if (!tok || tok->category != TokenCategory::Ident || tok->dont_expand()) return nullptr;
  const auto it = _macros.find(tok->text);
  if (it == _macros.end()) return nullptr;
  const std::shared_ptr<Macro> macro = it->second;
  if (macro->locked) {
    tok->set_dont_expand();
    return nullptr;
  }

  if (macro->builtin != Builtin::None) {
    const auto [replacement, next] = expand_builtin(macro->builtin, tok);
    pop_locks_until(tok->next, next);
    replacement->next = next;
    return replacement;
  }

  std::vector<MacroArg> args;
  Token *stop = tok->next;
  if (!macro->is_objlike) {
    if (!tok->next || !tok->next->is_punct(Punct::LParen)) return nullptr;
    stop = prepare_args(tok->next);
    if (!stop) {
      _ctx.report(tok->location, Severity::Error, fmt::format("unterminated invocation of macro '{}'", tok->text));
      return nullptr;
    }
    args = read_args(*macro, tok, stop);
  }

  Token *next = insert_expansion(subst_macro(*macro, macro->body, args, tok), stop, tok);
  if (next != stop) push_lock(macro, stop);
  return next;
}

// Joins the arguments of an invocation into one run of tokens, executing directives between them while no macro is
// locked. Returns the token after the closing parenthesis, or nullptr if the invocation is unterminated.
Token *Preprocessor::prepare_args(Token *lparen) {
  pop_locks(lparen);
  TokenList run{lparen, lparen};
  int depth = 0;
  for (Token *tok = lparen->next;;) {
    if (!tok || tok->category == TokenCategory::Eof) {
      // Unlink the directives already executed, so that the scan does not run them again.
      run.end_with(tok);
      return nullptr;
    }
    if (_locks.empty()) {
      if (is_hash(tok)) {
        tok = run_directive(tok, run);
        continue;
      }
    } else {
      // Unlock macros whose expansion ends at tok.
      pop_locks(tok);
      if (tok->category == TokenCategory::Ident) {
        const auto it = _macros.find(tok->text);
        if (it != _macros.end() && it->second->locked) tok->set_dont_expand();
      }
    }

    run.push_back(tok);
    if (tok->at_bol()) {
      tok->set_flag(lex::TokenFlag::AtBol, false);
      tok->set_flag(lex::TokenFlag::HasSpace);
    }
    if (depth == 0 && tok->is_punct(Punct::RParen)) return tok->next;
    if (tok->is_punct(Punct::LParen)) ++depth;
    else if (tok->is_punct(Punct::RParen)) --depth;
    tok = tok->next;
  }
}

// Splits the run joined by prepare_args at its top-level commas. stop is the token after the closing parenthesis.
std::vector<Preprocessor::MacroArg> Preprocessor::read_args(const Macro &macro, Token *call, const Token *stop) {
  std::vector<MacroArg> args;
  Token *cur = call->next->next;

  auto read_one_arg = [&](bool read_rest) -> Token * {
    TokenList arg;
    int depth = 0;
    while (cur->next != stop || !cur->is_punct(Punct::RParen)) {
      if (depth == 0 && !read_rest && cur->is_punct(Punct::Comma)) break;
      if (cur->is_punct(Punct::LParen)) ++depth;
      else if (cur->is_punct(Punct::RParen)) --depth;
      arg.push_back(clone_token(cur));
      cur = cur->next;
    }
    return arg.end_with(new_eof(call));
  };

  for (std::size_t i = 0; i < macro.params.size(); ++i) {
    if (i > 0) {
      if (cur->is_punct(Punct::Comma)) cur = cur->next;
      else _ctx.report(call->location, Severity::Error, fmt::format("too few arguments to macro '{}'", call->text));
    }
    args.push_back({macro.params[i], read_one_arg(false)});
  }

  if (macro.is_variadic()) {
    Token *va_toks = new_eof(call);
    if (cur->next != stop) {
      if (!macro.params.empty() && cur->is_punct(Punct::Comma)) cur = cur->next;
      va_toks = read_one_arg(true);
    }
    args.push_back({macro.va_args_name, va_toks, nullptr, true});
  }

  if (cur->next != stop)
    _ctx.report(call->location, Severity::Error, fmt::format("too many arguments to macro '{}'", call->text));
  return args;
}

Token *Preprocessor::expand_arg(MacroArg &arg) {
  if (!arg.expanded) arg.expanded = expand_tokens(clone_list(arg.tokens));
  return arg.expanded;
}

// Links body before stop and returns its first token, or stop if body is empty.
Token *Preprocessor::insert_expansion(Token *body, Token *stop, Token *call) {
  if (!body || body->category == TokenCategory::Eof) {
    if (call->has_space()) stop->set_flag(lex::TokenFlag::HasSpace);
    // A # after an empty expansion did not start its line, so it must not start a directive.
    if (call->at_bol() && !stop->is_punct(Punct::Hash)) stop->set_flag(lex::TokenFlag::AtBol);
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
  body->set_flag(lex::TokenFlag::AtBol, call->at_bol());
  body->set_flag(lex::TokenFlag::HasSpace, call->has_space());
  last->next = stop;
  return body;
}

Preprocessor::HeaderName Preprocessor::read_include_header(Token *tok) {
  if (!tok || tok->category == TokenCategory::Eof || tok->at_bol()) return {.next = tok};
  // A quoted header name is not a string literal, so a backslash in it does not start an escape sequence. The lexer
  // marks the token invalid if a backslash looks like a malformed escape (e.g., "dir\x.h").
  const bool quoted = (tok->category == TokenCategory::String && tok->encoding() == LiteralEncoding::None) ||
                      tok->category == TokenCategory::Invalid;
  if (quoted && tok->text.size() >= 2 && tok->text.starts_with('"') && tok->text.ends_with('"'))
    return {std::string(tok->text.substr(1, tok->text.size() - 2)), false, tok->next};
  if (tok->is_punct(Punct::LAngle)) {
    std::string path;
    tok = tok->next;
    while (tok && tok->category != TokenCategory::Eof && !tok->at_bol() && !tok->is_punct(Punct::RAngle)) {
      if (!path.empty() && tok->has_space()) path.push_back(' ');
      path.append(tok->text);
      tok = tok->next;
    }
    if (!tok || !tok->is_punct(Punct::RAngle)) return {.next = skip_line(tok)};
    return {std::move(path), true, tok->next};
  }
  // Computed #include: macro-expand the line and retry.
  const auto [line, next] = copy_line(tok);
  HeaderName header = read_include_header(expand_tokens(line));
  header.next = next;
  return header;
}

std::optional<VirtualFS::IncludeMatch> Preprocessor::resolve_header(std::string_view header, bool is_angled,
                                                                    support::SourceFileID includer, bool is_next) {
  const auto includer_path = includer ? _ctx.sources().name(includer) : std::string_view{};
  // The main file has no search index, so #include_next acts as #include there.
  std::optional<std::size_t> first_search_index;
  if (is_next && _include_depth > 0) first_search_index = _search_index ? *_search_index + 1 : 0;
  return _ctx.vfs().resolve_include(header, includer_path, _ctx.options().quote_include_dirs,
                                    _ctx.options().system_include_dirs, is_angled, first_search_index);
}

Preprocessor::BuiltinExpansion Preprocessor::expand_builtin(Builtin builtin, Token *tok) {
  const Token *site = tok->origin ? tok->origin : tok;
  switch (builtin) {
  case Builtin::File: {
    const auto id = site->display_file ? site->display_file : site->location.file;
    return {make_synthetic_string(tok, id ? _ctx.sources().name(id) : "<stdin>"), tok->next};
  }
  case Builtin::Line: return {make_synthetic_int(tok, site->display_line), tok->next};
  case Builtin::Counter: return {make_synthetic_int(tok, _ctx.next_counter()), tok->next};
  case Builtin::BaseFile: return {make_synthetic_string(tok, _base_file), tok->next};
  case Builtin::IncludeLevel: return {make_synthetic_int(tok, _include_depth), tok->next};
  // Fix __DATE__ and __TIME__ to the Unix epoch so that output is reproducible.
  case Builtin::Date: return {make_synthetic_string(tok, "Jan  1 1970"), tok->next};
  case Builtin::Time: return {make_synthetic_string(tok, "00:00:00"), tok->next};
  case Builtin::HasInclude: return has_include(tok, false);
  case Builtin::HasIncludeNext: return has_include(tok, true);
  case Builtin::HasFeature: {
    // No attribute or built-in function is supported yet, so __has_attribute, __has_c_attribute, and __has_builtin
    // report 0 for any operand.
    Token *next = tok->next;
    if (next->is_punct(Punct::LParen)) {
      int depth = 0;
      for (; next->category != TokenCategory::Eof; next = next->next) {
        if (next->is_punct(Punct::LParen)) ++depth;
        else if (next->is_punct(Punct::RParen) && --depth == 0) break;
      }
      if (next->is_punct(Punct::RParen)) next = next->next;
    }
    return {make_synthetic_int(tok, 0), next};
  }
  case Builtin::None: break;
  }
  std::unreachable();
}

Preprocessor::BuiltinExpansion Preprocessor::has_include(Token *tok, bool is_next) {
  Token *t = tok->next;
  if (!t->is_punct(Punct::LParen)) {
    _ctx.report(tok->location, Severity::Error, fmt::format("expected '(' after {}", tok->text));
    return {make_synthetic_int(tok, 0), t};
  }
  t = t->next;
  HeaderName header;
  if (t->category == TokenCategory::String || t->is_punct(Punct::LAngle) ||
      (t->category == TokenCategory::Invalid && t->text.starts_with('"'))) {
    header = read_include_header(t);
    t = header.next;
  } else {
    // Expand a computed operand up to its closing parenthesis.
    TokenList operand;
    for (int depth = 0; t->category != TokenCategory::Eof && (depth > 0 || !t->is_punct(Punct::RParen)); t = t->next) {
      if (t->is_punct(Punct::LParen)) ++depth;
      else if (t->is_punct(Punct::RParen)) --depth;
      operand.push_back(clone_token(t));
    }
    header = read_include_header(expand_tokens(operand.end_with(new_eof(t))));
  }
  if (t->is_punct(Punct::RParen)) {
    t = t->next;
  } else {
    _ctx.report(tok->location, Severity::Error, fmt::format("expected ')' after {} operand", tok->text));
  }
  const Token *site = tok->origin ? tok->origin : tok;
  const bool found = header.path && resolve_header(*header.path, header.is_angled, site->location.file, is_next);
  return {make_synthetic_int(tok, found ? 1 : 0), t};
}

Token *Preprocessor::include_file(Token *directive_tok, const VirtualFS::IncludeMatch &match) {
  const std::string_view path = match.path;
  const std::string normalized = VirtualFS::normalize_path(path);
  if (_pragma_once.contains(normalized)) return new_eof(directive_tok);
  if (_include_depth >= MAX_INCLUDE_DEPTH) {
    _ctx.report(directive_tok->location, Severity::Error, "maximum #include nesting depth exceeded");
    return new_eof(directive_tok);
  }

  const auto id = load_file(normalized);
  if (!id) {
    _ctx.report(directive_tok->location, Severity::Error, fmt::format("cannot open included file '{}'", path));
    return new_eof(directive_tok);
  }
  const i64 saved_delta = _line_delta;
  const auto saved_display = _display_file_override;
  const auto saved_search_index = _search_index;
  _line_delta = 0;
  _display_file_override = {};
  _search_index = match.search_index;

  ++_include_depth;
  auto raw = _lexer.tokenize(id);
  Token *included = preprocess_tokens(raw.head).head;
  --_include_depth;

  _line_delta = saved_delta;
  _display_file_override = saved_display;
  _search_index = saved_search_index;
  return included;
}

Token *Preprocessor::handle_line_directive(Token *tok) {
  // The directive's own tokens keep their physical line.
  const u32 next_line = tok->display_line + 1;
  const auto [copied, next] = copy_line(tok);
  Token *line = expand_tokens(copied);
  if (!line || !line->is_category(CCategory::PPNum)) {
    _ctx.report(tok->location, Severity::Error, "expected line number in #line directive");
    return next;
  }
  // The line number is a decimal digit sequence, even with a leading 0.
  u32 value = 0;
  const auto [end, err] = std::from_chars(line->text.data(), line->text.data() + line->text.size(), value);
  if (err != std::errc{} || end != line->text.data() + line->text.size() || value > 2147483647) {
    _ctx.report(line->location, Severity::Error, "invalid line number in #line directive");
    return next;
  }
  _line_delta = static_cast<i64>(value) - next_line;
  const Token *file = line->next;
  if (file && file->category == TokenCategory::String && file->encoding() == LiteralEncoding::None)
    _display_file_override = _ctx.sources().find_or_add(std::string(file->decoded_str));
  return next;
}

void Preprocessor::apply_line_map(Token *tok) {
  if (tok->origin) return;
  if (_line_delta != 0) tok->display_line = static_cast<u32>(tok->display_line + _line_delta);
  if (_display_file_override) tok->display_file = _display_file_override;
}

Token *Preprocessor::read_pragma_operator(Token *tok) {
  Token *lparen = tok->next;
  Token *str = lparen->is_punct(Punct::LParen) ? lparen->next : nullptr;
  Token *rparen = (str && str->category == TokenCategory::String) ? str->next : nullptr;
  if (!rparen || !rparen->is_punct(Punct::RParen)) {
    _ctx.report(tok->location, Severity::Error, "_Pragma takes a parenthesized string literal");
    return nullptr;
  }

  // Destringize the operand: drop the encoding prefix and quotes, then unescape \" and \\.
  std::string text = "#pragma ";
  std::string_view body = str->text.substr(str->text.find('"') + 1);
  body.remove_suffix(1);
  for (std::size_t i = 0; i < body.size(); ++i) {
    if (body[i] == '\\' && i + 1 < body.size() && (body[i + 1] == '\\' || body[i + 1] == '"')) ++i;
    text.push_back(body[i]);
  }

  Token *site = tok->origin ? tok->origin : tok;
  Token *head = _lexer.tokenize(text).head;
  Token *last = head;
  for (Token *t = head; t->category != TokenCategory::Eof; t = t->next) {
    t->location = tok->location;
    t->display_line = site->display_line;
    t->display_file = site->display_file;
    t->origin = site;
    last = t;
  }
  head->set_flag(lex::TokenFlag::AtBol);
  Token *after = rparen->next;
  // The pragma ends its line. A # after it did not start a line, so it must not start a directive.
  if (!after->is_punct(Punct::Hash)) after->set_flag(lex::TokenFlag::AtBol);
  pop_locks_until(lparen, after);
  last->next = after;
  return head;
}

TokenList Preprocessor::preprocess_tokens(Token *tok) {
  TokenList out;
  for (; tok && tok->category != TokenCategory::Eof; pop_locks(tok)) {
    apply_line_map(tok);
    if (is_ident(tok, "_Pragma")) {
      if (Token *pragma = read_pragma_operator(tok)) {
        tok = pragma;
        continue;
      }
    }
    if (Token *next = expand_macro(tok)) {
      tok = next;
      continue;
    }
    // A # inside an expansion is an ordinary token.
    if (is_hash(tok) && _locks.empty()) {
      tok = run_directive(tok, out);
      continue;
    }
    out.push_back(tok);
    tok = tok->next;
  }
  out.end_with(tok ? tok : new_eof(nullptr));
  return out;
}

Token *Preprocessor::expand_tokens(Token *tok) {
  TokenList out;
  for (; tok && tok->category != TokenCategory::Eof; pop_locks(tok)) {
    if (Token *next = expand_macro(tok)) {
      tok = next;
      continue;
    }
    out.push_back(tok);
    tok = tok->next;
  }
  return out.end_with(tok ? tok : new_eof(nullptr));
}

// Runs the directive introduced by hash_tok and returns the first token after the directive.
// An #include appends the included tokens to out.
Token *Preprocessor::run_directive(Token *hash_tok, TokenList &out) {
  Token *tok = hash_tok->next;

  // Null directive (# alone on a line).
  if (!tok || tok->at_bol() || tok->category == TokenCategory::Eof) return tok;

  if (is_ident(tok, "include") || is_ident(tok, "include_next")) {
    const bool is_next = (tok->text == "include_next");
    const auto header = read_include_header(tok->next);
    tok = skip_line(header.next);
    if (!header.path) {
      _ctx.report(hash_tok->location, Severity::Error, "expected filename in #include");
      return tok;
    }
    auto resolved = resolve_header(*header.path, header.is_angled, hash_tok->location.file, is_next);
    if (!resolved) {
      _ctx.report(hash_tok->location, Severity::Error, fmt::format("header '{}' not found", *header.path));
      return tok;
    }
    Token *included = include_file(hash_tok, *resolved);
    for (Token *t = included; t && t->category != TokenCategory::Eof; t = t->next) out.push_back(t);
    return tok;
  }

  if (is_ident(tok, "define")) {
    return read_macro_definition(tok->next);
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
    const auto [line, next] = copy_line(tok->next);
    tok = next;
    const bool val = eval_const_expr(line);
    _cond_stack.push_back({.seen_true = val});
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
    _cond_stack.push_back({.seen_true = val});
    if (!val) tok = skip_cond_incl(tok);
    return tok;
  }

  if (is_ident(tok, "elif") || is_ident(tok, "elifdef") || is_ident(tok, "elifndef")) {
    if (_cond_stack.empty() || _cond_stack.back().seen_else) {
      _ctx.report(hash_tok->location, Severity::Error, "stray #elif directive");
      tok = skip_line(tok->next);
      return tok;
    }
    auto &top = _cond_stack.back();
    if (top.seen_true) {
      tok = skip_cond_incl(skip_line(tok->next));
      return tok;
    }
    bool val = false;
    if (tok->text == "elif") {
      const auto [line, next] = copy_line(tok->next);
      tok = next;
      val = eval_const_expr(line);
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
    top.seen_true = val;
    if (!val) tok = skip_cond_incl(tok);
    return tok;
  }

  if (is_ident(tok, "else")) {
    if (_cond_stack.empty() || _cond_stack.back().seen_else) {
      _ctx.report(hash_tok->location, Severity::Error, "stray #else directive");
      tok = skip_line(tok->next);
      return tok;
    }
    auto &top = _cond_stack.back();
    top.seen_else = true;
    tok = skip_line(tok->next);
    if (top.seen_true) tok = skip_cond_incl(tok);
    return tok;
  }

  if (is_ident(tok, "endif")) {
    if (_cond_stack.empty()) _ctx.report(hash_tok->location, Severity::Error, "stray #endif directive");
    else _cond_stack.pop_back();
    tok = skip_line(tok->next);
    return tok;
  }

  if (is_ident(tok, "line")) {
    return handle_line_directive(tok->next);
  }

  // GNU line marker (e.g., # 7 "file.c" 1). The flags after the file name are ignored.
  if (tok->is_category(CCategory::PPNum)) {
    return handle_line_directive(tok);
  }

  if (is_ident(tok, "error") || is_ident(tok, "warning")) {
    const Severity sev = (tok->text == "error") ? Severity::Error : Severity::Warning;
    const auto [message, next] = copy_line(tok->next);
    _ctx.report(hash_tok->location, sev, join_tokens(message));
    return next;
  }

  if (is_ident(tok, "pragma")) {
    if (is_ident(tok->next, "once")) {
      if (hash_tok->location.file)
        _pragma_once.insert(VirtualFS::normalize_path(_ctx.sources().name(hash_tok->location.file)));
      return skip_line(tok->next);
    }
    // Keep any other pragma for later stages and -E output.
    Token *end = skip_line(tok);
    out.push_back(hash_tok);
    for (Token *t = tok; t != end; t = t->next) {
      apply_line_map(t);
      out.push_back(t);
    }
    return end;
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
  const Token *prev = nullptr;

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
    }
    if (tok->has_space() || (!at_line_start && would_paste(prev, tok))) out.push_back(' ');

    out.append(tok->text);
    at_line_start = false;
    prev = tok;
  }

  if (!at_line_start) out.push_back('\n');
  return out;
}

} // namespace pepp::tc::c
