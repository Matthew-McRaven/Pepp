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

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/ds/alloc/object_arena.hpp"
#include "core/ds/hashed_string_pool.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/token.hpp"
#include "core/langs/c/pp/error.hpp"
#include "core/langs/c/pp/span_cursor.hpp"

namespace pepp::tc::c {

enum class BuiltinMacro : u8 {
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
  HasEmbed,
  HasAttribute,
  HasStdAttribute,
  HasBuiltin,
};

struct Macro {
  bool function_like = false;
  // Unset for a non-variadic macro.
  IdentID va_args_id;
  // The parameter array and body are copied into the long arena. The body has no end-of-file token.
  std::span<const IdentID> parameters;
  std::span<const Token> body;
  BuiltinMacro builtin = BuiltinMacro::None;
  // Where the name was defined. Unset for a predefined macro.
  support::SourceLocation definition;
  // The source stack disables the macro until it removes the replacement list.
  bool disabled = false;

  bool is_variadic() const noexcept { return static_cast<bool>(va_args_id); }
};

struct MacroArg {
  IdentID ident_id;
  std::span<const Token> unexpanded;
  // Unset before prescan. An empty span is a cached result.
  std::optional<std::span<Token>> expanded;
  bool is_va_args = false;
  // Set if the invocation omits the variable arguments (e.g., G(1) for G(f, ...)).
  bool is_omitted = false;
};

// Returns the index of the first matching punctuator outside parentheses, or the number of tokens if none matches.
std::size_t skip_until(std::span<const Token> tokens, Punct punct);
// Returns the tokens between the parentheses after the __VA_OPT__ at an index, or nullopt if a parenthesis is missing.
std::optional<std::span<const Token>> va_opt_operand(std::span<const Token> tokens, std::size_t i);
// Returns the number of tokens in a __VA_OPT__ with this operand, including its parentheses.
inline std::size_t va_opt_length(std::span<const Token> operand) { return operand.size() + 3; }

// Warn of each __VA_ARGS__ or __VA_OPT__. Omit a variadic macro's replacement list from the tokens (C23 6.10.4p5).
void check_variadic_identifiers(CompileContext &ctx, std::span<const Token> tokens);

// Return spans into the tokens supplied between the invocation's parentheses.
std::vector<MacroArg> bind_macro_args(CompileContext &ctx, const Macro &macro, const Token &call,
                                      std::span<const Token> remaining);

// The defined macros, stored in an arena that must outlive the table. Removed or replaced macros stay there until the
// arena resets. A lookup by identifier token uses the token's ID and does not hash text.
// The assembler's MacroTable (compile/macro) stores bodies as text and selects a definition by name and argument count.
class MacroTable {
public:
  MacroTable(bts::ObjectArena &arena, bts::HashedStringPool &idents) : _arena(arena), _idents(idents) {}
  // Returns null if the identifier is not a macro.
  Macro *find(const Token &name) const;
  Macro *find(std::string_view name) const;
  bool contains(const Token &name) const { return find(name) != nullptr; }
  bool contains(std::string_view name) const { return find(name) != nullptr; }
  // Add a macro, replacing any existing macro with the same name.
  void define(std::string_view name, const Macro &macro);
  // Add a macro under the ID of an identifier token, so that a UCN and its UTF-8 form find the same macro.
  void define(const Token &name, const Macro &macro);
  void undef(std::string_view name);

private:
  IdentID find_id(std::string_view name) const;
  Macro *find(IdentID id) const;
  void set(IdentID id, const Macro &macro);

  bts::ObjectArena &_arena;
  bts::HashedStringPool &_idents;
  std::unordered_map<IdentID, Macro *, bts::handle_hash<IdentID>> _macros;
};

// Parse the tokens after #define and add the macro, or return why the definition is malformed.
std::expected<void, PPError> read_macro_definition(CompileContext &ctx, MacroTable &macros, SpanCursor &cursor);
// Define a macro from the text after #define (e.g., F(x) x ## L), giving its tokens the location.
std::expected<void, PPError> define_macro(CompileContext &ctx, MacroTable &macros, std::string_view definition,
                                          support::SourceLocation location);
// Remove the macro named after #undef. Warn if the implementation reserves it. Report a missing name at the site.
std::expected<void, PPError> read_macro_undefinition(CompileContext &ctx, MacroTable &macros, SpanCursor &cursor,
                                                     SourceSite site);
// Undefine a macro from the text after #undef, giving the text's tokens the location.
std::expected<void, PPError> undefine_macro(CompileContext &ctx, MacroTable &macros, std::string_view text,
                                            support::SourceLocation location);

// Store the replacement tokens and their text in the long arena.
void define_object_like_macro(CompileContext &ctx, MacroTable &macros, std::string_view name, std::string_view body);
// Install macros selected by the target layout and language standard, along with built-in IDs.
void install_predefined_macros(CompileContext &ctx, MacroTable &macros);

} // namespace pepp::tc::c
