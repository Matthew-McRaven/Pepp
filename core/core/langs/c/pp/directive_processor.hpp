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
#include <optional>
#include <span>
#include <string>
#include <unordered_set>
#include <vector>
#include "core/integers.h"
#include "core/langs/c/pp/conditionals.hpp"
#include "core/langs/c/pp/dependencies.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/if_expr.hpp"
#include "core/langs/c/pp/span_cursor.hpp"

namespace pepp::tc::c {

class CompileContext;
class MacroTable;
class SourceStack;
struct EmbedParameters;
struct HeaderName;
struct ResolvedHeader;

enum class ExpansionMode {
  // Expand macros in a replacement or directive operand.
  Ordinary,
  // Also interpret the defined operator in a conditional expression.
  Conditional,
};

class DirectiveProcessor {
public:
  using Expander = std::function<std::vector<Token>(std::span<const Token>, ExpansionMode)>;
  DirectiveProcessor(CompileContext &ctx, MacroTable &macros, SourceStack &sources, Expander expand);

  // Clear conditional state and dependencies on a successful open.
  void reset(support::SourceFileID main_file);
  // Report an unterminated conditional once at main-file EOF.
  void finish(support::SourceFileID main_file);
  // Read the file directive and skip inactive groups before returning.
  std::optional<std::span<Token>> run_directive(const Token &hash);
  // Execute the supplied tokens after the hash.
  // The processor copies a macro's replacement tokens. Token text and decoded string bytes must outlive the definition.
  // The short arena holds any retained pragma and any #embed token.
  std::optional<std::span<Token>> run_directive_line(const Token &hash, std::span<Token> line);
  // Returns the value of a limit clause, or nothing after an error, reporting a negative value as one.
  std::optional<std::size_t> evaluate_embed_limit(std::span<Token> clause);
  // Returns the header name that starts the operands, or that starts their macro expansion, or nothing if neither does.
  // On success, moves the read position past the name, into the expansion when the name came from it.
  std::optional<HeaderName> read_header_operand(SpanCursor &cursor);
  const DependencyCollector &dependencies() const noexcept { return _dependencies; }

private:
  void run_define(SpanCursor &cursor);
  void run_undef(const Token &hash, SpanCursor &cursor);
  void run_include(const Token &hash, SpanCursor &cursor, bool is_next);
  // Returns the tokens replacing the directive, or nothing if it expands to no tokens or is invalid.
  std::optional<std::span<Token>> run_embed(const Token &hash, SpanCursor &cursor);
  std::optional<std::span<Token>> run_pragma(const Token &hash, SpanCursor &cursor);
  void run_if(SpanCursor &cursor);
  void run_ifdef(const Token &hash, SpanCursor &cursor, bool negated);
  void run_elif(const Token &hash, SpanCursor &cursor, Directive kind);
  void run_else(const Token &hash, const SpanCursor &cursor);
  void run_endif(const Token &hash, const SpanCursor &cursor);
  void run_line(const Token &hash, const SpanCursor &cursor, Directive kind);
  // Returns true if the operand is a defined macro. Reports the given error if it is not an identifier.
  bool read_defined_operand(const Token &hash, SpanCursor &cursor, PPNullaryError missing_name);
  // Report any token after the operands of the named directive (C23 6.10p1).
  void check_end_of_line(std::string_view directive, const SpanCursor &cursor);
  void skip_untaken_groups();
  bool evaluate_directive_expression(const SpanCursor &cursor);
  // Expand the operands as in #if, then evaluate them. Diagnostics at the end point past the given token.
  PPValue evaluate_operands(std::span<Token> operands, const Token &last);
  // Returns the tokens inside a clause after macro replacement, or an empty vector if the parameter is absent.
  std::vector<Token> expand_parameter_clause(std::optional<std::span<Token>> clause);
  // Returns the tokens expanded from the bytes of a resource under the parameters of its #embed.
  std::vector<Token> expand_embed(const Token &hash, std::string_view path, std::string_view bytes,
                                  const EmbedParameters &parameters);
  void enter_include(const Token &hash, const ResolvedHeader &header);
  std::optional<ResolvedHeader> resolve_directive_header(const Token &hash, const HeaderName &header, bool is_next);
  // Adds the header found for a directive to the sources and dependencies, and returns its ID.
  support::SourceFileID add_dependency(const Token &hash, const ResolvedHeader &header);

  CompileContext &_ctx;
  MacroTable &_macros;
  SourceStack &_sources;
  Expander _expand;
  Conditionals _conditionals;
  DependencyCollector _dependencies;
  bool _reported_unterminated = false;
  // Normalized paths of files containing #pragma once.
  std::unordered_set<std::string> _pragma_once;
};

} // namespace pepp::tc::c
