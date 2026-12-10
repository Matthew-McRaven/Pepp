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
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "core/langs/c/context.hpp"
#include "core/langs/c/lexer.hpp"
#include "core/langs/c/token.hpp"

namespace pepp::tc::c {

// The C89-C23 preprocessor transforming arena-allocated token lists in place.
class Preprocessor {
public:
  explicit Preprocessor(CompileContext &ctx);

  // Define a macro from "NAME" (expands to 1) or "NAME=BODY" (matching CLI -D).
  void define_cli(std::string_view spec);
  // Define an object-like macro by lexing body as its replacement list.
  void define(std::string_view name, std::string_view body);
  void undef(std::string_view name);
  bool is_defined(std::string_view name) const noexcept;

  TokenList preprocess(support::SourceFileID file_id);
  TokenList preprocess_file(std::string_view path);
  TokenList preprocess_string(std::string name, std::string contents);

private:
  using BuiltinHandler = std::function<Token *(const Token *)>;

  struct Macro {
    std::string name;
    bool is_objlike = true;
    bool is_variadic = false;
    std::string va_args_name;
    std::vector<std::string> params;
    Token *body = nullptr;
    BuiltinHandler handler;
    // Set while the scan is inside this macro's expansion, so that a name produced by the expansion stays unexpanded.
    bool locked = false;
  };

  // A locked macro and the first token after its expansion, which unlocks it.
  struct Lock {
    std::shared_ptr<Macro> macro;
    const Token *stop;
  };

  struct CondState {
    enum class Kind : u8 { Then, Elif, Else };
    Kind kind = Kind::Then;
    bool included = false;
    bool seen_true = false;
  };

  struct MacroArg {
    std::string name;
    Token *tokens = nullptr;
    // The fully expanded tokens, computed on first use.
    Token *expanded = nullptr;
    bool is_va_args = false;
  };

  void init_predefined_macros();
  Token *clone_token(const Token *tok);
  Token *clone_list(const Token *tok, const Token *end = nullptr);
  Token *make_synthetic_int(const Token *origin, i64 value);
  Token *make_synthetic_string(const Token *origin, std::string_view text);
  Token *new_eof(const Token *origin);

  // Expands macros and runs directives in a source file's tokens.
  Token *preprocess_tokens(Token *tok);
  // Expands macros in an Eof-terminated list without running directives.
  Token *expand_tokens(Token *tok);
  Token *run_directive(Token *hash_tok, Token *&out);
  Token *skip_cond_incl(Token *tok);
  Token *skip_line(Token *tok);
  Token *copy_line(Token *&rest, Token *tok);
  bool eval_const_expr(Token *&rest, Token *tok);

  void read_macro_definition(Token *&rest, Token *tok);
  bool expand_macro(Token *&rest, Token *tok);
  Token *prepare_args(Token *lparen);
  std::vector<MacroArg> read_args(const Macro &macro, Token *call, const Token *stop);
  Token *expand_arg(MacroArg &arg);
  Token *subst_macro(const Macro &macro, std::vector<MacroArg> &args, const Token *call_site);
  Token *insert_expansion(Token *body, Token *stop, Token *call);
  void push_lock(std::shared_ptr<Macro> macro, const Token *stop);
  void pop_locks(const Token *tok);
  Token *stringize(const Token *hash_tok, const Token *arg);
  Token *paste_tokens(const Token *lhs, const Token *rhs);

  std::optional<std::string> read_include_header(Token *&rest, Token *tok, bool &is_angled);
  Token *include_file(Token *directive_tok, std::string_view path);
  void handle_line_directive(Token *&rest, Token *tok);

  CompileContext &_ctx;
  Lexer _lexer;
  std::unordered_map<std::string, std::shared_ptr<Macro>> _macros;
  std::unordered_set<std::string> _pragma_once;
  // Innermost lock last.
  std::vector<Lock> _locks;
  std::vector<CondState> _cond_stack;
  std::string _base_file;
  u32 _include_depth = 0;
  u32 _line_delta = 0;
  support::SourceFileID _display_file_override;
};

// Reports each invalid or stray token left in a preprocessed list.
// Must run after preprocessing, so that skipped groups, #error text, and -E output stay silent.
void report_invalid_tokens(const Token *head, CompileContext &ctx);

// Formats a preprocessed token list as C source text, adding #line markers when line_markers is true.
std::string format_preprocessed(const Token *head, const CompileContext &ctx, bool line_markers = false);

} // namespace pepp::tc::c
