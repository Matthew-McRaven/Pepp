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

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "core/ds/string_compare.hpp"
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
  enum class Builtin : u8 {
    None,
    File,
    Line,
    Counter,
    BaseFile,
    IncludeLevel,
    Date,
    Time,
    HasInclude,
    HasIncludeNext,
    HasFeature,
  };

  // A built-in macro's expansion, up to the token after its operands.
  struct BuiltinExpansion {
    Token *replacement;
    Token *next;
  };

  struct Macro {
    bool is_objlike = true;
    // Empty for a non-variadic macro.
    std::string va_args_name;
    std::vector<std::string> params;
    Token *body = nullptr;
    Builtin builtin = Builtin::None;
    // Set while the scan is within this macro's expansion, so a recursive use of its name stays unexpanded.
    bool locked = false;

    bool is_variadic() const noexcept { return !va_args_name.empty(); }
  };

  // A macro locked until the scan reaches stop, the first token after its expansion.
  struct Lock {
    std::shared_ptr<Macro> macro;
    const Token *stop;
  };

  struct CondState {
    bool seen_else = false;
    // Set once a group of this conditional has been included.
    bool seen_true = false;
  };

  struct MacroArg {
    std::string name;
    Token *tokens = nullptr;
    // Null until first use.
    Token *expanded = nullptr;
    bool is_va_args = false;
  };

  void init_predefined_macros();
  // Replaces any macro with the same name.
  void add_macro(std::string name, Macro macro);
  Token *clone_token(const Token *tok);
  Token *clone_list(const Token *tok, const Token *end = nullptr);
  Token *make_synthetic_int(const Token *origin, i64 value);
  Token *make_synthetic_string(const Token *origin, std::string_view text);
  Token *new_eof(const Token *origin);
  // Returns a list holding only the Eof token.
  TokenList empty_list();

  // Applies #line to a token read from the current file.
  void apply_line_map(Token *tok);
  // Replaces a _Pragma operator by the #pragma line spelled by its operand, which the scan then runs as a directive.
  // Returns the line's first token, or nullptr if the operand is malformed.
  Token *read_pragma_operator(Token *tok);
  // Expands macros and runs directives in a source file's tokens.
  TokenList preprocess_tokens(Token *tok);
  // Expands macros in an Eof-terminated list.
  Token *expand_tokens(Token *tok);
  Token *run_directive(Token *hash_tok, TokenList &out);
  Token *skip_cond_incl(Token *tok);
  Token *skip_line(Token *tok);
  // A copied line, and the token where scanning resumes.
  struct CopiedLine {
    Token *tokens;
    Token *next;
  };
  CopiedLine copy_line(Token *tok);
  bool eval_const_expr(Token *line);
  // Expands macros in an #if expression and replaces each defined operator by its value.
  Token *read_const_expr(Token *tok);

  // Returns the first token of the next line.
  Token *read_macro_definition(Token *tok);
  // Reports an error and returns false if the replacement list of macro is malformed.
  bool check_macro_body(const Macro &macro);
  // Returns the first token to scan after expanding tok, or nullptr if tok stays (e.g., an unterminated invocation).
  Token *expand_macro(Token *tok);
  Token *prepare_args(Token *lparen);
  std::vector<MacroArg> read_args(const Macro &macro, Token *call, const Token *stop);
  Token *expand_arg(MacroArg &arg);
  // Substitutes args into body, which is macro.body or a __VA_OPT__ operand.
  Token *subst_macro(const Macro &macro, const Token *body, std::vector<MacroArg> &args, const Token *call_site);
  Token *insert_expansion(Token *body, Token *stop, Token *call);
  void push_lock(std::shared_ptr<Macro> macro, const Token *stop);
  void pop_locks(const Token *tok);
  void pop_locks_until(Token *tok, const Token *end);
  Token *stringize(const Token *hash_tok, const Token *arg);
  Token *paste_tokens(const Token *lhs, const Token *rhs);

  struct HeaderName {
    // Empty if the tokens do not form a header name.
    std::optional<std::string> path;
    bool is_angled = false;
    // The first token after the header name.
    Token *next = nullptr;
  };
  HeaderName read_include_header(Token *tok);
  // Finds a header. If is_next, the search starts after the current file's search index.
  std::optional<VirtualFS::IncludeMatch> resolve_header(std::string_view header, bool is_angled,
                                                        support::SourceFileID includer, bool is_next);
  BuiltinExpansion expand_builtin(Builtin builtin, Token *tok);
  // Reads the operand of __has_include or __has_include_next after tok and replaces tok with 1 if the header exists,
  // otherwise 0.
  BuiltinExpansion has_include(Token *tok, bool is_next);
  Token *include_file(Token *directive_tok, const VirtualFS::IncludeMatch &match);
  // Return the ID of a file at a normalized path, reading it on first use. Return the invalid ID if it cannot be read.
  support::SourceFileID load_file(const std::string &normalized);
  // Returns the first token of the next line.
  Token *handle_line_directive(Token *tok);

  CompileContext &_ctx;
  Lexer _lexer;
  std::unordered_map<std::string, std::shared_ptr<Macro>, bts::cs_hash, bts::cs_eq> _macros;
  std::unordered_set<std::string> _pragma_once;
  // Ordered from outermost to innermost.
  std::vector<Lock> _locks;
  std::vector<CondState> _cond_stack;
  std::string _base_file;
  u32 _include_depth = 0;
  // Index into the search directories of the current file, or nullopt if not found in one.
  std::optional<std::size_t> _search_index;
  // Added to the physical line of each later token in the current file.
  i64 _line_delta = 0;
  support::SourceFileID _display_file_override;
};

// Reports each invalid or stray token left in a preprocessed list.
// Must run after preprocessing, so that skipped groups, #error text, and -E output stay silent.
void report_invalid_tokens(const Token *head, CompileContext &ctx);

// Formats a preprocessed token list as C source text, adding #line markers when line_markers is true.
std::string format_preprocessed(const Token *head, const CompileContext &ctx, bool line_markers = false);

} // namespace pepp::tc::c
