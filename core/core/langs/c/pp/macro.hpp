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
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "core/ds/string_compare.hpp"
#include "core/langs/c/context.hpp"
#include "core/langs/c/lex/token.hpp"

namespace pepp::tc::c {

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

struct MacroArg {
  std::string name;
  Token *tokens = nullptr;
  // Null until first use.
  Token *expanded = nullptr;
  bool is_va_args = false;
};

// The defined macros, and the macros locked against recursive expansion.
class MacroTable {
public:
  // Returns null if the name is not a macro.
  std::shared_ptr<Macro> find(std::string_view name) const;
  bool contains(std::string_view name) const noexcept { return _macros.contains(name); }
  // Add a macro, replacing any existing macro with the same name.
  void add(std::string name, Macro macro);
  void remove(std::string_view name);

  // Lock a macro until the scan reaches the first token after its expansion.
  void lock(std::shared_ptr<Macro> macro, const Token *stop);
  // Unlock the macros whose expansion ends at the token.
  void unlock_at(const Token *tok);
  // Unlock every macro expansion ending in a token range, excluding its last token.
  void unlock_until(Token *tok, const Token *end);
  bool has_locks() const noexcept { return !_locks.empty(); }

private:
  struct Lock {
    std::shared_ptr<Macro> macro;
    const Token *stop;
  };
  std::unordered_map<std::string, std::shared_ptr<Macro>, bts::cs_hash, bts::cs_eq> _macros;
  // Ordered from outermost to innermost.
  std::vector<Lock> _locks;
};

// Parses a #define, adds its macro, and returns the first token of the next line.
Token *read_macro_definition(CompileContext &ctx, MacroTable &macros, Token *tok);

} // namespace pepp::tc::c
